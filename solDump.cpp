/// solDump: print the blocks of .sol files as text, with SolReader.h. No ROOT needed.
///
///   solDump FILE.sol...            one line per block, then a summary per file
///   solDump -c FILE.sol...         summary only (formats, blocks, time span, rate, hits per channel)
///   solDump -n 20 -s 1000 FILE     20 blocks, starting at block 1000
///   solDump --ch 3 FILE            channel 3 only
///   solDump -t FILE                also the trace samples (analog probe 0); -T: all probes
///   solDump -v FILE                every field of each block (Hit::PrintAll)
///
/// Line: block ch energy [energy_short] timestamp[ns] fine flags_high flags_low traceLen
/// (fields the block's format does not have print as '-').
/// Exit 1 when a file cannot be opened or is damaged (bad header, bad length, cut-off last block).

#include <getopt.h>
#include <cinttypes>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>

#include "SolReader.h"

static const char * FormatName(unsigned short f){
  switch(f){
    case DataFormat::ALL: return "ALL";
    case DataFormat::OneTrace: return "OneTrace";
    case DataFormat::NoTrace: return "NoTrace";
    case DataFormat::Minimum: return "Minimum";
    case DataFormat::MiniWithFineTime: return "MiniWithFineTime";
    case DataFormat::Raw: return "Raw";
    default: return "unknown";
  }
}

struct Options {
  long long first = 0, count = -1;
  int channel = -1;
  bool summaryOnly = false, trace = false, allProbes = false, verbose = false;
};

static void Usage(const char * prog){
  printf("%s [options] FILE.sol...\n"
         "  -c, --count       summary only\n"
         "  -n, --blocks N    print N blocks (default all)\n"
         "  -s, --skip N      start at block N\n"
         "      --ch C        channel C only\n"
         "  -t, --trace       also the trace samples (analog probe 0)\n"
         "  -T, --all-probes  also all trace probes (2 analog, 4 digital)\n"
         "  -v, --verbose     every field of each block\n", prog);
}

static void PrintTrace(const Hit * h, bool all){
  const size_t n = h->traceLenght;
  if( n == 0 ) return;
  printf("    ap0:");
  for( size_t i = 0; i < n; i++ ) printf(" %d", h->analog_probes[0][i]);
  printf("\n");
  if( !all || h->dataType != DataFormat::ALL ) return;
  printf("    ap1:");
  for( size_t i = 0; i < n; i++ ) printf(" %d", h->analog_probes[1][i]);
  printf("\n");
  for( int k = 0; k < 4; k++ ){
    printf("    dp%d:", k);
    for( size_t i = 0; i < n; i++ ) printf(" %u", h->digital_probes[k][i]);
    printf("\n");
  }
}

static bool DumpFile(const char * path, const Options & o){
  FILE * test = fopen(path, "rb");
  if( test == nullptr ){ fprintf(stderr, "cannot open %s\n", path); return false; }
  fclose(test);

  SolReader r(path);
  const Hit * h = r.hit;
  std::map<unsigned short, uint64_t> formats;   /// block identifier -> blocks
  std::map<int, uint64_t> perCh;
  uint64_t blocks = 0, printed = 0, tFirst = 0, tLast = 0, tMin = UINT64_MAX, tMax = 0, backward = 0, prev = 0;
  int rc = 0;
  bool header = false;

  while( (rc = r.ReadNextBlock()) == 0 ){
    const bool psd = (h->DPPType == DPPType::PSD);
    formats[0xAA00 | h->dataType | (psd ? 0x10 : 0)]++;
    const bool hasTime = h->dataType != DataFormat::Raw;
    if( hasTime ){
      perCh[h->channel]++;
      if( blocks == 0 ) tFirst = h->timestamp;
      if( blocks > 0 && h->timestamp < prev ) backward++;
      prev = tLast = h->timestamp;
      if( h->timestamp < tMin ) tMin = h->timestamp;
      if( h->timestamp > tMax ) tMax = h->timestamp;
    }
    const long long idx = (long long) blocks++;

    if( o.summaryOnly || idx < o.first ) continue;
    if( o.count >= 0 && (long long) printed >= o.count ) continue;
    if( o.channel >= 0 && (!hasTime || h->channel != o.channel) ) continue;
    printed++;

    if( o.verbose ){
      printf("---- %s block %lld\n", path, idx);
      const_cast<Hit *>(h)->PrintAll();
      if( o.trace || o.allProbes ) PrintTrace(h, o.allProbes);
      continue;
    }
    if( !header ){
      printf("# %s\n# %8s %3s %6s %6s %16s %5s %5s %6s %6s\n", path, "block", "ch", "energy", "eShort",
             "timestamp[ns]", "fine", "flagH", "flagL", "trLen");
      header = true;
    }
    if( h->dataType == DataFormat::Raw ){
      printf("  %8lld  Raw block, %zu bytes\n", idx, h->dataSize);
      continue;
    }
    const bool fine = h->dataType != DataFormat::Minimum;
    const bool flags = h->dataType == DataFormat::ALL || h->dataType == DataFormat::OneTrace || h->dataType == DataFormat::NoTrace;
    const bool trace = h->dataType == DataFormat::ALL || h->dataType == DataFormat::OneTrace;
    printf("  %8lld %3u %6u ", idx, h->channel, h->energy);
    if( psd ) printf("%6u ", h->energy_short); else printf("%6s ", "-");
    printf("%16" PRIu64 " ", h->timestamp);
    if( fine ) printf("%5u ", h->fine_timestamp); else printf("%5s ", "-");
    if( flags ) printf("0x%02X 0x%03X ", h->flags_high_priority, h->flags_low_priority); else printf("%5s %6s ", "-", "-");
    if( trace ) printf("%6zu\n", h->traceLenght); else printf("%6s\n", "-");
    if( trace && (o.trace || o.allProbes) ) PrintTrace(h, o.allProbes);
  }

  //--- summary
  printf("== %s: %.1f kB, %" PRIu64 " blocks\n", path, r.GetFileSize() / 1024.0, blocks);
  for( auto & f : formats )
    printf("   0x%04X  %s %s: %" PRIu64 " blocks\n", f.first, FormatName(f.first & 0xF), (f.first & 0x10) ? "PSD" : "PHA", f.second);
  if( !perCh.empty() ){
    const double span = (tMax - tMin) * 1e-9;
    printf("   time stamps %" PRIu64 " .. %" PRIu64 " ns (first %" PRIu64 ", last %" PRIu64 "), %.3f s",
           tMin, tMax, tFirst, tLast, span);
    if( span > 0 ) printf(", %.1f Hz", blocks / span);
    printf("\n");
    if( backward ) printf("   %" PRIu64 " blocks earlier than the block before (not time-ordered)\n", backward);
    printf("   hits per channel:");
    int k = 0;
    for( auto & c : perCh ) printf("%s %2d:%-8" PRIu64, (k++ % 8 == 0) ? "\n    " : "", c.first, c.second);
    printf("\n");
  }
  if( rc < -1 ){
    const char * what = rc == -2 ? "bad block header" : rc == -3 ? "trace/raw length beyond the buffer" : "last block cut off";
    printf("   DAMAGED: %s after block %" PRIu64 "; the rest of the file is not read\n", what, blocks);
    return false;
  }
  return true;
}

int main(int argc, char ** argv){
  Options o;
  static struct option longOpts[] = {
    {"count", no_argument, nullptr, 'c'},
    {"blocks", required_argument, nullptr, 'n'},
    {"skip", required_argument, nullptr, 's'},
    {"ch", required_argument, nullptr, 'C'},
    {"trace", no_argument, nullptr, 't'},
    {"all-probes", no_argument, nullptr, 'T'},
    {"verbose", no_argument, nullptr, 'v'},
    {"help", no_argument, nullptr, 'h'},
    {nullptr, 0, nullptr, 0}};
  int c;
  while( (c = getopt_long(argc, argv, "cn:s:tTvh", longOpts, nullptr)) != -1 ){
    switch(c){
      case 'c': o.summaryOnly = true; break;
      case 'n': o.count = atoll(optarg); break;
      case 's': o.first = atoll(optarg); break;
      case 'C': o.channel = atoi(optarg); break;
      case 't': o.trace = true; break;
      case 'T': o.allProbes = true; break;
      case 'v': o.verbose = true; break;
      case 'h': Usage(argv[0]); return 0;
      default: Usage(argv[0]); return 1;
    }
  }
  if( optind >= argc ){ Usage(argv[0]); return 1; }
  bool ok = true;
  for( int i = optind; i < argc; i++ ) ok &= DumpFile(argv[i], o);
  return ok ? 0 : 1;
}
