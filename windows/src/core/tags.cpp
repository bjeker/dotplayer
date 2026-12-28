#include "tags.h"
#include <algorithm>
#include <fstream>
#include "text.h"

namespace {

constexpr uint64_t kMaxBlock = 16 * 1024 * 1024;  // largest single tag or picture read
constexpr int kMaxBlocks = 2000;
constexpr size_t kMaxText = 300;

using Bytes = std::vector<uint8_t>;

class FileReader {
public:
    explicit FileReader(const std::filesystem::path& path) : in_(path, std::ios::binary) {
        std::error_code error;
        size_ = std::filesystem::file_size(path, error);
        if (error || !in_) size_ = 0;
    }
    uint64_t size() const { return size_; }

    // Returns exactly `length` bytes, or nothing.
    Bytes read(uint64_t offset, uint64_t length) {
        if (length == 0 || length > kMaxBlock || offset > size_ || length > size_ - offset) return {};
        Bytes data(static_cast<size_t>(length));
        in_.clear();
        in_.seekg(std::streamoff(offset));
        in_.read(reinterpret_cast<char*>(data.data()), std::streamsize(length));
        if (uint64_t(in_.gcount()) != length) return {};
        return data;
    }

private:
    std::ifstream in_;
    uint64_t size_ = 0;
};

uint32_t bigEndian(const Bytes& d, size_t at, int count = 4) {
    uint32_t value = 0;
    for (int i = 0; i < count && at + i < d.size(); i++) value = (value << 8) | d[at + i];
    return value;
}

uint32_t littleEndian(const Bytes& d, size_t at) {
    uint32_t value = 0;
    for (int i = 3; i >= 0; i--) value = (value << 8) | (at + i < d.size() ? d[at + i] : 0);
    return value;
}

// ID3 "syncsafe" integer: seven useful bits per byte.
uint32_t syncSafe(const Bytes& d, size_t at) {
    uint32_t value = 0;
    for (int i = 0; i < 4 && at + i < d.size(); i++) value = (value << 7) | (d[at + i] & 0x7f);
    return value;
}

bool startsWith(const Bytes& d, const char* magic, size_t at = 0) {
    for (size_t i = 0; magic[i]; i++) {
        if (at + i >= d.size() || d[at + i] != uint8_t(magic[i])) return false;
    }
    return true;
}

void appendUtf8(std::string& out, uint32_t code) {
    if (code < 0x80) {
        out += char(code);
    } else if (code < 0x800) {
        out += char(0xC0 | (code >> 6));
        out += char(0x80 | (code & 0x3F));
    } else if (code < 0x10000) {
        out += char(0xE0 | (code >> 12));
        out += char(0x80 | ((code >> 6) & 0x3F));
        out += char(0x80 | (code & 0x3F));
    } else {
        out += char(0xF0 | (code >> 18));
        out += char(0x80 | ((code >> 12) & 0x3F));
        out += char(0x80 | ((code >> 6) & 0x3F));
        out += char(0x80 | (code & 0x3F));
    }
}

// Cuts long text without splitting a UTF-8 character.
std::string clip(std::string text) {
    if (text.size() <= kMaxText) return text;
    size_t end = kMaxText;
    while (end > 0 && (text[end] & 0xC0) == 0x80) end--;
    return text.substr(0, end);
}

// ID3 encodings: 0 Latin-1, 1 UTF-16 with BOM, 2 UTF-16BE, 3 UTF-8. Stops at the first zero.
std::string decodeText(const Bytes& d, size_t from, int encoding) {
    std::string out;
    if (encoding == 1 || encoding == 2) {
        bool big = encoding == 2;
        if (encoding == 1 && from + 1 < d.size()) {
            big = d[from] == 0xFE;
            if (d[from] == 0xFE || d[from] == 0xFF) from += 2;
        }
        for (size_t i = from; i + 1 < d.size() && out.size() < kMaxText; i += 2) {
            uint32_t unit = big ? (d[i] << 8) | d[i + 1] : (d[i + 1] << 8) | d[i];
            if (!unit) break;
            if (unit >= 0xD800 && unit < 0xDC00 && i + 3 < d.size()) {
                const uint32_t low = big ? (d[i + 2] << 8) | d[i + 3] : (d[i + 3] << 8) | d[i + 2];
                unit = 0x10000 + ((unit - 0xD800) << 10) + (low - 0xDC00);
                i += 2;
            }
            appendUtf8(out, unit <= 0x10FFFF ? unit : 0xFFFD);
        }
    } else {
        for (size_t i = from; i < d.size() && d[i] && out.size() < kMaxText + 4; i++) {
            if (encoding == 0) appendUtf8(out, d[i]);
            else out += char(d[i]);
        }
    }
    return clip(out);
}

std::string* fieldFor(Tags& tags, const std::string& name) {
    if (name == "TIT2" || name == "TT2" || name == "TITLE") return &tags.title;
    if (name == "TPE1" || name == "TP1" || name == "ARTIST") return &tags.artist;
    if (name == "TPE2" || name == "TP2" || name == "ALBUMARTIST") return &tags.albumArtist;
    if (name == "TALB" || name == "TAL" || name == "ALBUM") return &tags.album;
    if (name == "TRCK" || name == "TRK" || name == "TRACKNUMBER") return &tags.track;
    if (name == "TPOS" || name == "TPA" || name == "DISCNUMBER") return &tags.disc;
    return nullptr;
}

// Keeps the front cover (kind 3) over any other picture.
void keepPicture(Tags& tags, Bytes data, uint32_t kind) {
    if (isSupportedImage(data) && (tags.picture.empty() || kind == 3)) tags.picture = std::move(data);
}

void readPictureFrame(const std::string& id, const Bytes& body, Tags& tags) {
    if (body.size() < 6) return;
    const int encoding = body[0];
    size_t at = 1;
    if (id == "PIC") {
        at = 4;  // three letters of image format
    } else {
        while (at < body.size() && body[at]) at++;  // MIME type
        at++;
    }
    if (at >= body.size()) return;
    const uint32_t kind = body[at++];
    // Skip the description: UTF-16 ends with two zero bytes, others with one.
    if (encoding == 1 || encoding == 2) {
        while (at + 1 < body.size() && (body[at] || body[at + 1])) at += 2;
        at += 2;
    } else {
        while (at < body.size() && body[at]) at++;
        at++;
    }
    if (at < body.size()) keepPicture(tags, Bytes(body.begin() + std::ptrdiff_t(at), body.end()), kind);
}

// Undo "unsynchronisation": a zero byte inserted after every 0xFF.
Bytes removeUnsync(const Bytes& data) {
    Bytes out;
    out.reserve(data.size());
    for (size_t i = 0; i < data.size(); i++) {
        if (!(data[i] == 0 && i > 0 && data[i - 1] == 0xFF)) out.push_back(data[i]);
    }
    return out;
}

void readId3(FileReader& file, uint64_t start, Tags& tags) {
    const Bytes header = file.read(start, 10);
    if (!startsWith(header, "ID3")) return;
    const int version = header[3];
    const bool unsynced = header[5] & 0x80;
    Bytes data = file.read(start + 10, syncSafe(header, 6));
    if (unsynced && version < 4) data = removeUnsync(data);

    size_t offset = 0;
    if ((header[5] & 0x40) && version > 2) {  // extended header
        offset = version == 4 ? syncSafe(data, 0) : size_t(bigEndian(data, 0)) + 4;
    }
    const size_t idLength = version == 2 ? 3 : 4;
    const size_t headerLength = version == 2 ? 6 : 10;

    for (int frame = 0; frame < kMaxBlocks; frame++) {
        if (offset > data.size() || data.size() - offset < headerLength || !data[offset]) return;
        const std::string id(data.begin() + std::ptrdiff_t(offset), data.begin() + std::ptrdiff_t(offset + idLength));
        size_t size = version == 2 ? bigEndian(data, offset + 3, 3)
                      : version == 4 ? syncSafe(data, offset + 4)
                                     : bigEndian(data, offset + 4);
        const int flags = version == 2 ? 0 : data[offset + 9];
        const size_t begin = offset + headerLength;
        if (size > data.size() - begin) return;
        offset = begin + size;
        if (!size) continue;

        Bytes body(data.begin() + std::ptrdiff_t(begin), data.begin() + std::ptrdiff_t(offset));
        if (version == 4 && ((flags & 2) || unsynced)) body = removeUnsync(body);
        if (version == 4 && (flags & 1) && body.size() >= 4) body.erase(body.begin(), body.begin() + 4);

        if (std::string* field = fieldFor(tags, id)) {
            if (!body.empty()) *field = decodeText(body, 1, body[0]);
        } else if (id == "APIC" || id == "PIC") {
            readPictureFrame(id, body, tags);
        }
    }
}

void readVorbisComments(const Bytes& data, Tags& tags) {
    size_t at = 4 + size_t(littleEndian(data, 0));  // skip the vendor string
    if (at > data.size() || data.size() - at < 4) return;
    const uint32_t count = littleEndian(data, at);
    at += 4;
    for (uint32_t i = 0; i < count && i < kMaxBlocks; i++) {
        if (data.size() - at < 4) return;
        const size_t length = littleEndian(data, at);
        at += 4;
        if (length > data.size() - at) return;
        const std::string comment(data.begin() + std::ptrdiff_t(at), data.begin() + std::ptrdiff_t(at + length));
        at += length;
        const size_t equals = comment.find('=');
        if (equals == std::string::npos) continue;
        std::string key = comment.substr(0, equals);
        for (char& c : key) c = char(std::toupper(static_cast<unsigned char>(c)));
        if (std::string* field = fieldFor(tags, key)) *field = clip(comment.substr(equals + 1).c_str());
    }
}

void readFlacPicture(const Bytes& data, Tags& tags) {
    const uint32_t kind = bigEndian(data, 0);
    size_t at = 8 + size_t(bigEndian(data, 4));  // MIME type
    if (at > data.size() || data.size() - at < 4) return;
    at += 4 + size_t(bigEndian(data, at)) + 16;  // description, then dimensions
    if (at > data.size() || data.size() - at < 4) return;
    const size_t length = bigEndian(data, at);
    at += 4;
    if (length > data.size() - at) return;
    keepPicture(tags, Bytes(data.begin() + std::ptrdiff_t(at), data.begin() + std::ptrdiff_t(at + length)), kind);
}

void readFlac(FileReader& file, uint64_t offset, Tags& tags) {
    offset += 4;
    bool last = false;
    for (int block = 0; !last && block < kMaxBlocks; block++) {
        const Bytes header = file.read(offset, 4);
        if (header.empty()) return;
        const int type = header[0] & 0x7F;
        const uint32_t length = bigEndian(header, 1, 3);
        last = header[0] & 0x80;
        offset += 4;
        if (type == 4) readVorbisComments(file.read(offset, length), tags);
        if (type == 6) readFlacPicture(file.read(offset, length), tags);
        offset += length;
    }
}

void readWav(FileReader& file, Tags& tags) {
    uint64_t offset = 12;
    for (int chunk = 0; chunk < kMaxBlocks; chunk++) {
        const Bytes header = file.read(offset, 8);
        if (header.empty()) return;
        const uint32_t size = littleEndian(header, 4);
        if (lowerAscii(std::string(header.begin(), header.begin() + 4)) == "id3 ") return readId3(file, offset + 8, tags);
        offset += 8 + uint64_t(size) + (size & 1);
    }
}

}  // namespace

bool isSupportedImage(const std::vector<uint8_t>& data) {
    return startsWith(data, "\xFF\xD8\xFF") || startsWith(data, "\x89PNG\r\n");
}

Tags readTags(const std::filesystem::path& path) {
    Tags tags;
    try {
        FileReader file(path);
        const Bytes header = file.read(0, 12);
        if (startsWith(header, "ID3")) {
            readId3(file, 0, tags);
            // Some FLAC files have an ID3 tag stuck in front.
            const uint64_t end = 10 + uint64_t(syncSafe(header, 6)) + ((header[5] & 0x10) ? 10 : 0);
            if (startsWith(file.read(end, 4), "fLaC")) readFlac(file, end, tags);
        } else if (startsWith(header, "fLaC")) {
            readFlac(file, 0, tags);
        } else if (startsWith(header, "RIFF")) {
            readWav(file, tags);
        }
    } catch (const std::exception&) {
        // A damaged tag never stops a song from being listed.
    }
    return tags;
}
