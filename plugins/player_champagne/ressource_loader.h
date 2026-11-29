#pragma once

#include <string>
#include <vector>
#include <map>
#include <memory>
#include <cstring>
#include <fstream>
#include <zlib.h>
#include "../../src/runtime_log.h"

/**
 * ResourceLoader - Load files from compressed tar.gz resource bundle
 */
class ResourceLoader {
public:
    struct FileInfo {
        std::string name;
        std::vector<uint8_t> data;
    };

    /**
     * Load and extract all files from ressources.bin (tar.gz)
     * Returns true if successful
     */
    static bool loadBundle(const std::string& bundlePath) {
        std::ifstream file(bundlePath, std::ios::binary);
        if (!file.is_open()) {
            runtime_log::errorf("Failed to open ressources.bin: %s", bundlePath.c_str());
            return false;
        }

        // Read all data
        file.seekg(0, std::ios::end);
        size_t fileSize = file.tellg();
        file.seekg(0, std::ios::beg);
        
        std::vector<uint8_t> compressedData(fileSize);
        file.read(reinterpret_cast<char*>(compressedData.data()), fileSize);
        file.close();

        // Decompress gzip
        std::vector<uint8_t> decompressed;
        if (!decompressGzip(compressedData, decompressed)) {
            runtime_log::errorf("Failed to decompress ressources.bin");
            return false;
        }

        // Parse tar format
        return parseTar(decompressed);
    }

    /**
     * Get file data from loaded bundle
     */
    static std::vector<uint8_t> getFile(const std::string& filename) {
        auto it = fileCache_.find(filename);
        if (it != fileCache_.end()) {
            return it->second;
        }
        return std::vector<uint8_t>();
    }

    /**
     * Get file as string
     */
    static std::string getFileString(const std::string& filename) {
        auto data = getFile(filename);
        return std::string(reinterpret_cast<const char*>(data.data()), data.size());
    }

    /**
     * Save file to disk (for images, etc)
     */
    static bool extractFile(const std::string& filename, const std::string& outputPath) {
        auto data = getFile(filename);
        if (data.empty()) {
            return false;
        }

        std::ofstream out(outputPath, std::ios::binary);
        if (!out.is_open()) {
            return false;
        }
        out.write(reinterpret_cast<const char*>(data.data()), data.size());
        out.close();
        return true;
    }

private:
    static std::map<std::string, std::vector<uint8_t>> fileCache_;

    /**
     * Decompress gzip data
     */
    static bool decompressGzip(const std::vector<uint8_t>& compressed, std::vector<uint8_t>& decompressed) {
        z_stream stream;
        stream.zalloc = Z_NULL;
        stream.zfree = Z_NULL;
        stream.opaque = Z_NULL;
        stream.avail_in = 0;
        stream.next_in = Z_NULL;

        // Initialize with gzip magic (16 + MAX_WBITS)
        if (inflateInit2(&stream, 16 + MAX_WBITS) != Z_OK) {
            return false;
        }

        stream.avail_in = compressed.size();
        stream.next_in = const_cast<uint8_t*>(compressed.data());

        decompressed.resize(1024 * 1024); // Start with 1MB
        stream.avail_out = decompressed.size();
        stream.next_out = decompressed.data();
        size_t totalSize = 0;

        int ret;
        do {
            if (stream.avail_out == 0) {
                // Need more space
                size_t oldSize = decompressed.size();
                decompressed.resize(oldSize * 2);
                stream.avail_out = oldSize;
                stream.next_out = decompressed.data() + oldSize;
            }

            ret = inflate(&stream, Z_NO_FLUSH);
            if (ret == Z_STREAM_ERROR) {
                inflateEnd(&stream);
                return false;
            }
        } while (ret != Z_STREAM_END);

        totalSize = stream.total_out;
        inflateEnd(&stream);

        decompressed.resize(totalSize);
        return true;
    }

    /**
     * Parse tar archive format
     */
    static bool parseTar(const std::vector<uint8_t>& tarData) {
        const uint8_t* data = tarData.data();
        size_t pos = 0;
        size_t size = tarData.size();

        while (pos + 512 <= size) {
            const uint8_t* header = data + pos;
            
            // Check for end-of-archive marker (two zero blocks)
            if (std::all_of(header, header + 512, [](uint8_t b) { return b == 0; })) {
                break;
            }

            // Parse header
            std::string filename(reinterpret_cast<const char*>(header), 100);
            filename.erase(filename.find('\0'));

            // Get file size (octal string)
            std::string sizeStr(reinterpret_cast<const char*>(header + 124), 12);
            size_t fileSize = std::stoul(sizeStr, nullptr, 8);

            // Skip directories
            if (filename.back() == '/') {
                pos += 512 + ((fileSize + 511) / 512) * 512;
                continue;
            }

            // Read file data
            pos += 512;
            if (pos + fileSize <= size) {
                std::vector<uint8_t> fileData(data + pos, data + pos + fileSize);
                fileCache_[filename] = fileData;
            }

            pos += ((fileSize + 511) / 512) * 512;
        }

        return !fileCache_.empty();
    }
};

// Static member initialization
std::map<std::string, std::vector<uint8_t>> ResourceLoader::fileCache_;
