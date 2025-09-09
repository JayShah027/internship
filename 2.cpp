    /*
  mtzip.cpp
  Multithreaded compressor/decompressor using zlib.

  Build (Linux):
    g++ -O3 -std=c++17 mtzip.cpp -o mtzip -lz -pthread

  Usage:
    Compress:
      ./mtzip -c input_file output_file [num_threads]
    Decompress:
      ./mtzip -d input_file output_file [num_threads]

  Notes:
    - Requires zlib development headers (e.g., apt install zlib1g-dev on Debian/Ubuntu).
    - Output format: MAGIC(8) | version(1) | chunk_count(8) | for each chunk: orig_size(8) comp_size(8) | all compressed chunk bytes concatenated
*/

#include <zlib.h>
#include <iostream>
#include <fstream>
#include <vector>
#include <thread>
#include <future>
#include <chrono>
#include <cstring>
#include <cstdint>
#include <algorithm>

using namespace std;
using hrclock = chrono::high_resolution_clock;

static const char MAGIC[] = "MTZIPv1"; // short magic (null-terminated not required)
static const size_t MAGIC_LEN = 7;
static const uint8_t VERSION = 1;

struct ChunkHeader {
    uint64_t orig_size;
    uint64_t comp_size;
};

struct ChunkJob {
    size_t index;
    vector<unsigned char> data; // input data for compression OR compressed data for decompression
    uint64_t orig_size;         // used during decompress
};

vector<unsigned char> compress_buffer(const unsigned char* src, size_t src_len, size_t* out_len, int level = Z_BEST_SPEED) {
    uLongf bound = compressBound(static_cast<uLong>(src_len));
    vector<unsigned char> out(bound);
    int ret = compress2(out.data(), &bound, src, static_cast<uLong>(src_len), level);
    if (ret != Z_OK) throw runtime_error("zlib compress2 failed");
    out.resize(bound);
    *out_len = bound;
    return out;
}

vector<unsigned char> decompress_buffer(const unsigned char* src, size_t src_len, size_t expected_out_len) {
    vector<unsigned char> out(expected_out_len);
    uLongf outlen = static_cast<uLongf>(expected_out_len);
    int ret = uncompress(out.data(), &outlen, src, static_cast<uLong>(src_len));
    if (ret != Z_OK) throw runtime_error("zlib uncompress failed or wrong expected size");
    out.resize(outlen);
    return out;
}

void write_u64(ofstream &ofs, uint64_t x) {
    ofs.write(reinterpret_cast<const char*>(&x), sizeof(x));
}
uint64_t read_u64(ifstream &ifs) {
    uint64_t x = 0;
    ifs.read(reinterpret_cast<char*>(&x), sizeof(x));
    return x;
}

int compress_file(const string &inpath, const string &outpath, unsigned num_threads) {
    // read input file
    ifstream ifs(inpath, ios::binary | ios::ate);
    if (!ifs) { cerr << "Failed to open input file\n"; return 1; }
    streamsize total = ifs.tellg();
    ifs.seekg(0, ios::beg);
    if (total == 0) { cerr << "Input file empty\n"; return 1; }

    vector<unsigned char> filebuf(static_cast<size_t>(total));
    if (!ifs.read(reinterpret_cast<char*>(filebuf.data()), total)) { cerr << "Failed reading file\n"; return 1; }
    ifs.close();

    // decide chunk size: aim for chunks ~4-8MB depending on file size and threads
    size_t target_chunk = max<size_t>(4 * 1024 * 1024, static_cast<size_t>(total) / (num_threads * 4 + 1));
    vector<pair<size_t,size_t>> ranges;
    for (size_t pos = 0; pos < filebuf.size();) {
        size_t len = min(target_chunk, filebuf.size() - pos);
        ranges.emplace_back(pos, len);
        pos += len;
    }
    size_t chunk_count = ranges.size();

    cout << "Compressing " << inpath << " (" << total << " bytes) into " << chunk_count << " chunks using " << num_threads << " threads\n";

    // Launch compression tasks
    vector<future<pair<size_t, vector<unsigned char>>>> futures;
    futures.reserve(chunk_count);
    for (size_t i = 0; i < chunk_count; ++i) {
        auto [pos, len] = ranges[i];
        futures.emplace_back(async(launch::async, [i, pos, len, &filebuf]() -> pair<size_t, vector<unsigned char>> {
            size_t outlen = 0;
            vector<unsigned char> out = compress_buffer(filebuf.data() + pos, len, &outlen, Z_BEST_COMPRESSION);
            // pack: we'll prefix with header later
            // return index and data
            return make_pair(i, std::move(out));
        }));
    }

    // collect results in order
    vector<vector<unsigned char>> compressed_chunks(chunk_count);
    for (auto &f : futures) {
        auto pr = f.get();
        compressed_chunks[pr.first] = std::move(pr.second);
    }

    // write output file with header
    ofstream ofs(outpath, ios::binary);
    if (!ofs) { cerr << "Failed to open output file for writing\n"; return 1; }
    // Write magic + version
    ofs.write(MAGIC, MAGIC_LEN);
    ofs.put(static_cast<char>(VERSION));
    // Write number of chunks
    write_u64(ofs, chunk_count);
    // Write chunk headers placeholders (we'll fill sizes then write data)
    vector<ChunkHeader> headers(chunk_count);
    for (size_t i = 0; i < chunk_count; ++i) {
        headers[i].orig_size = ranges[i].second;
        headers[i].comp_size = compressed_chunks[i].size();
        write_u64(ofs, headers[i].orig_size);
        write_u64(ofs, headers[i].comp_size);
    }
    // Write compressed data sequentially
    for (size_t i = 0; i < chunk_count; ++i) {
        ofs.write(reinterpret_cast<const char*>(compressed_chunks[i].data()), compressed_chunks[i].size());
    }
    ofs.close();
    cout << "Compression complete: output size " << std::filesystem::file_size(outpath) << " bytes\n";
    return 0;
}

int decompress_file(const string &inpath, const string &outpath, unsigned num_threads) {
    ifstream ifs(inpath, ios::binary | ios::ate);
    if (!ifs) { cerr << "Failed to open compressed file\n"; return 1; }
    streamsize total = ifs.tellg();
    ifs.seekg(0, ios::beg);

    // Read and validate header
    char magic_buf[MAGIC_LEN];
    ifs.read(magic_buf, MAGIC_LEN);
    if (ifs.gcount() != (streamsize)MAGIC_LEN || memcmp(magic_buf, MAGIC, MAGIC_LEN) != 0) { cerr << "Not a mtzip file (magic mismatch)\n"; return 1; }
    uint8_t ver = static_cast<uint8_t>(ifs.get());
    if (ver != VERSION) { cerr << "Unsupported version\n"; return 1; }
    uint64_t chunk_count = read_u64(ifs);
    vector<ChunkHeader> headers(chunk_count);
    for (size_t i = 0; i < chunk_count; ++i) {
        headers[i].orig_size = read_u64(ifs);
        headers[i].comp_size = read_u64(ifs);
    }

    // Read compressed chunks into memory (we must know offsets)
    vector<vector<unsigned char>> compressed_chunks(chunk_count);
    for (size_t i = 0; i < chunk_count; ++i) {
        uint64_t cs = headers[i].comp_size;
        compressed_chunks[i].resize(cs);
        ifs.read(reinterpret_cast<char*>(compressed_chunks[i].data()), cs);
        if (ifs.gcount() != static_cast<streamsize>(cs)) { cerr << "Truncated file while reading chunk\n"; return 1; }
    }
    ifs.close();

    cout << "Decompressing " << inpath << " (" << total << " bytes) into " << chunk_count << " chunks using " << num_threads << " threads\n";

    // Launch decompression tasks
    vector<future<pair<size_t, vector<unsigned char>>>> futures;
    futures.reserve(chunk_count);
    for (size_t i = 0; i < chunk_count; ++i) {
        futures.emplace_back(async(launch::async, [i, &compressed_chunks, &headers]() -> pair<size_t, vector<unsigned char>> {
            size_t expected = static_cast<size_t>(headers[i].orig_size);
            const auto &buf = compressed_chunks[i];
            auto out = decompress_buffer(buf.data(), buf.size(), expected);
            return make_pair(i, std::move(out));
        }));
    }

    // collect and write in order
    ofstream ofs(outpath, ios::binary);
    if (!ofs) { cerr << "Failed to open output for decompressed file\n"; return 1; }
    vector<vector<unsigned char>> decompressed(chunk_count);
    for (auto &f : futures) {
        auto pr = f.get();
        decompressed[pr.first] = std::move(pr.second);
    }
    // write
    for (size_t i = 0; i < chunk_count; ++i) {
        ofs.write(reinterpret_cast<const char*>(decompressed[i].data()), decompressed[i].size());
    }
    ofs.close();
    cout << "Decompression complete: output size " << std::filesystem::file_size(outpath) << " bytes\n";
    return 0;
}

int main(int argc, char** argv) {
    if (argc < 4) {
        cout << "Usage:\n  Compress:   " << argv[0] << " -c input output [num_threads]\n";
        cout << "  Decompress: " << argv[0] << " -d input output [num_threads]\n";
        return 1;
    }
    string mode = argv[1];
    string inpath = argv[2];
    string outpath = argv[3];
    unsigned num_threads = thread::hardware_concurrency();
    if (argc >= 5) num_threads = max<unsigned>(1, stoi(argv[4]));

    auto t0 = hrclock::now();
    int ret = 0;
    if (mode == string("-c")) {
        ret = compress_file(inpath, outpath, num_threads);
    } else if (mode == string("-d")) {
        ret = decompress_file(inpath, outpath, num_threads);
    } else {
        cerr << "Unknown mode: " << mode << "\n";
        return 1;
    }
    auto t1 = hrclock::now();
    chrono::duration<double> sec = t1 - t0;
    cout << "Elapsed time: " << sec.count() << " s\n";
    return ret;
}
