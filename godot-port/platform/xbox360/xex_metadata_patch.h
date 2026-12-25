#ifndef GODOT_XBOX360_XEX_METADATA_PATCH_H
#define GODOT_XBOX360_XEX_METADATA_PATCH_H

/* Patch title ID, dashboard name and version inside an unencrypted XEX2 built
 * by the pinned xsdk elf2xex.py. The editor exporter copies a prebuilt XEX
 * template, so this repackages the embedded metadata without needing the
 * original linked ELF. The page descriptor chain, image digest and header
 * digest are recomputed after the metadata changes. */

#include <stdint.h>
#include <string.h>
#include <string>
#include <vector>

namespace xbox360_xex {

static inline uint32_t read_u32(const uint8_t *data, size_t size, size_t offset, bool *ok) {
    if (!ok || !*ok || offset + 4 > size) {
        if (ok) *ok = false;
        return 0;
    }
    return ((uint32_t)data[offset] << 24) | ((uint32_t)data[offset + 1] << 16) |
            ((uint32_t)data[offset + 2] << 8) | (uint32_t)data[offset + 3];
}

static inline uint16_t read_u16(const uint8_t *data, size_t size, size_t offset, bool *ok) {
    if (!ok || !*ok || offset + 2 > size) {
        if (ok) *ok = false;
        return 0;
    }
    return (uint16_t)(((uint16_t)data[offset] << 8) | data[offset + 1]);
}

static inline void write_u32(std::vector<uint8_t> &data, size_t offset, uint32_t value) {
    data[offset] = (uint8_t)(value >> 24);
    data[offset + 1] = (uint8_t)(value >> 16);
    data[offset + 2] = (uint8_t)(value >> 8);
    data[offset + 3] = (uint8_t)value;
}

static inline void write_u16(std::vector<uint8_t> &data, size_t offset, uint16_t value) {
    data[offset] = (uint8_t)(value >> 8);
    data[offset + 1] = (uint8_t)value;
}

/* Compact SHA-1 used for XEX page and header digests. */
class Sha1 {
    uint32_t state[5];
    uint64_t bit_count;
    uint8_t buffer[64];
    size_t buffer_size;

    static uint32_t rol(uint32_t value, int bits) {
        return (value << bits) | (value >> (32 - bits));
    }

    void transform(const uint8_t block[64]) {
        uint32_t words[80];
        for (int i = 0; i < 16; ++i) {
            words[i] = ((uint32_t)block[i * 4] << 24) | ((uint32_t)block[i * 4 + 1] << 16) |
                    ((uint32_t)block[i * 4 + 2] << 8) | (uint32_t)block[i * 4 + 3];
        }
        for (int i = 16; i < 80; ++i) {
            words[i] = rol(words[i - 3] ^ words[i - 8] ^ words[i - 14] ^ words[i - 16], 1);
        }
        uint32_t a = state[0], b = state[1], c = state[2], d = state[3], e = state[4];
        for (int i = 0; i < 80; ++i) {
            uint32_t f, k;
            if (i < 20) {
                f = (b & c) | ((~b) & d);
                k = 0x5A827999u;
            } else if (i < 40) {
                f = b ^ c ^ d;
                k = 0x6ED9EBA1u;
            } else if (i < 60) {
                f = (b & c) | (b & d) | (c & d);
                k = 0x8F1BBCDCu;
            } else {
                f = b ^ c ^ d;
                k = 0xCA62C1D6u;
            }
            const uint32_t temp = rol(a, 5) + f + e + k + words[i];
            e = d;
            d = c;
            c = rol(b, 30);
            b = a;
            a = temp;
        }
        state[0] += a;
        state[1] += b;
        state[2] += c;
        state[3] += d;
        state[4] += e;
    }

public:
    Sha1() : bit_count(0), buffer_size(0) {
        state[0] = 0x67452301u;
        state[1] = 0xEFCDAB89u;
        state[2] = 0x98BADCFEu;
        state[3] = 0x10325476u;
        state[4] = 0xC3D2E1F0u;
    }

    void update(const uint8_t *data, size_t size) {
        bit_count += (uint64_t)size * 8u;
        while (size > 0) {
            const size_t take = (buffer_size + size <= 64) ? size : (64 - buffer_size);
            memcpy(buffer + buffer_size, data, take);
            buffer_size += take;
            data += take;
            size -= take;
            if (buffer_size == 64) {
                transform(buffer);
                buffer_size = 0;
            }
        }
    }

    void finish(uint8_t digest[20]) {
        const uint64_t length = bit_count;
        const uint8_t one = 0x80;
        update(&one, 1);
        const uint8_t zero = 0;
        while (buffer_size != 56) update(&zero, 1);
        uint8_t length_bytes[8];
        for (int i = 0; i < 8; ++i) length_bytes[i] = (uint8_t)(length >> (56 - i * 8));
        update(length_bytes, 8);
        for (int i = 0; i < 5; ++i) {
            digest[i * 4] = (uint8_t)(state[i] >> 24);
            digest[i * 4 + 1] = (uint8_t)(state[i] >> 16);
            digest[i * 4 + 2] = (uint8_t)(state[i] >> 8);
            digest[i * 4 + 3] = (uint8_t)state[i];
        }
    }
};

static inline void sha1_bytes(const uint8_t *data, size_t size, uint8_t digest[20]) {
    Sha1 sha;
    sha.update(data, size);
    sha.finish(digest);
}

static inline bool parse_version(const std::string &text, uint32_t &r_version, std::string &r_error) {
    if (text.empty()) {
        r_error = "title version must use major.minor.build.fix";
        return false;
    }
    /* Limits are exclusive: 4/4/16/8 bits for major/minor/build/fix. */
    const uint32_t limits[4] = { 16u, 16u, 65536u, 256u };
    uint32_t parts[4] = { 0, 0, 0, 0 };
    int part = 0;
    size_t start = 0;
    for (size_t i = 0; i <= text.size(); ++i) {
        if (i == text.size() || text[i] == '.') {
            if (i == start || part >= 4) {
                r_error = "title version must use four non-negative decimal components";
                return false;
            }
            uint32_t value = 0;
            const uint32_t limit = limits[part];
            for (size_t j = start; j < i; ++j) {
                const char digit_char = text[j];
                if (digit_char < '0' || digit_char > '9') {
                    r_error = "title version must use four non-negative decimal components";
                    return false;
                }
                /* value is always below limit <= 65536 here, so multiply and
                 * add cannot overflow before the range check. Reject as soon
                 * as the component reaches its limit; long strings stop early. */
                value = value * 10u + (uint32_t)(digit_char - '0');
                if (value >= limit) {
                    r_error = "title version component is out of range (4/4/16/8 bits)";
                    return false;
                }
            }
            parts[part++] = value;
            start = i + 1;
        }
    }
    if (part != 4) {
        r_error = "title version must use four non-negative decimal components";
        return false;
    }
    r_version = (parts[0] << 28) | (parts[1] << 24) | (parts[2] << 8) | parts[3];
    return true;
}

static inline bool validate_metadata(const std::string &title_id, const std::string &title_name,
        const std::string &title_version, uint32_t &r_title_id, uint32_t &r_version,
        std::string &r_error) {
    if (title_id.size() != 8) {
        r_error = "title ID must contain exactly eight hexadecimal digits";
        return false;
    }
    uint32_t id = 0;
    for (size_t i = 0; i < title_id.size(); ++i) {
        const char value = title_id[i];
        int digit = -1;
        if (value >= '0' && value <= '9') digit = value - '0';
        else if (value >= 'a' && value <= 'f') digit = value - 'a' + 10;
        else if (value >= 'A' && value <= 'F') digit = value - 'A' + 10;
        if (digit < 0) {
            r_error = "title ID must contain exactly eight hexadecimal digits";
            return false;
        }
        id = (id << 4) | (uint32_t)digit;
    }
    if (title_name.empty()) {
        r_error = "title name must not be empty";
        return false;
    }
    bool has_printable = false;
    for (size_t i = 0; i < title_name.size(); ++i) {
        const unsigned char value = (unsigned char)title_name[i];
        if (value < 0x20 || value == 0x7F) {
            r_error = "title name must not contain ASCII control characters";
            return false;
        }
        if (value > 0x20) has_printable = true;
    }
    if (!has_printable) {
        r_error = "title name must not be whitespace";
        return false;
    }
    if (title_name.size() > 0x700) {
        r_error = "title name is too long for the XEX title database";
        return false;
    }
    if (!parse_version(title_version, r_version, r_error)) return false;
    r_title_id = id;
    return true;
}

struct Layout {
    uint32_t header_size;
    uint32_t security_offset;
    uint32_t image_base;
    uint32_t execution_info_offset;
    uint32_t resource_info_offset;
    uint32_t file_format_offset;
    uint32_t image_size;
    uint32_t page_size;
};

static inline bool read_layout(const std::vector<uint8_t> &xex, Layout &r_layout, std::string &r_error) {
    if (xex.size() < 0x1000 || memcmp(&xex[0], "XEX2", 4) != 0) {
        r_error = "not an unencrypted XEX2 file";
        return false;
    }
    bool ok = true;
    r_layout.header_size = read_u32(xex.data(), xex.size(), 0x08, &ok);
    r_layout.security_offset = read_u32(xex.data(), xex.size(), 0x10, &ok);
    const uint32_t header_count = read_u32(xex.data(), xex.size(), 0x14, &ok);
    if (!ok || r_layout.header_size > xex.size() || r_layout.security_offset + 0x184 > r_layout.header_size ||
            0x18 + (uint64_t)header_count * 8 > r_layout.security_offset || header_count > 64) {
        r_error = "malformed XEX2 header tables";
        return false;
    }
    r_layout.image_base = 0;
    r_layout.execution_info_offset = 0;
    r_layout.resource_info_offset = 0;
    r_layout.file_format_offset = 0;
    for (uint32_t i = 0; i < header_count; ++i) {
        const size_t entry = 0x18 + (size_t)i * 8;
        const uint32_t key = read_u32(xex.data(), xex.size(), entry, &ok);
        const uint32_t value = read_u32(xex.data(), xex.size(), entry + 4, &ok);
        const uint32_t offset = value & 0x7FFFFFFFu;
        if (key == 0x00010201u) r_layout.image_base = value;
        else if (key == 0x00040006u) r_layout.execution_info_offset = offset;
        else if (key == 0x000002FFu) r_layout.resource_info_offset = offset;
        else if (key == 0x000003FFu) r_layout.file_format_offset = offset;
    }
    if (!ok || r_layout.image_base == 0 || r_layout.execution_info_offset == 0 ||
            r_layout.resource_info_offset == 0 || r_layout.file_format_offset == 0) {
        r_error = "XEX2 is missing required title metadata blocks";
        return false;
    }
    if (r_layout.execution_info_offset + 24 > r_layout.header_size ||
            r_layout.resource_info_offset + 20 > r_layout.header_size ||
            r_layout.file_format_offset + 16 > r_layout.header_size) {
        r_error = "XEX2 metadata block offsets are outside the header";
        return false;
    }
    r_layout.image_size = read_u32(xex.data(), xex.size(), r_layout.security_offset + 4, &ok);
    const uint32_t image_flags = read_u32(xex.data(), xex.size(), r_layout.security_offset + 0x10C, &ok);
    r_layout.page_size = (image_flags & 0x10000000u) ? 0x1000u : 0x10000u;
    if (!ok || r_layout.image_size == 0 || r_layout.image_size % r_layout.page_size != 0) {
        r_error = "XEX2 image size is malformed";
        return false;
    }
    return true;
}

struct CompressionBlocks {
    std::vector<uint32_t> data_bytes;
    std::vector<uint32_t> zero_bytes;
};

static inline bool read_compression_blocks(const std::vector<uint8_t> &xex, const Layout &layout,
        CompressionBlocks &r_blocks, std::string &r_error) {
    bool ok = true;
    const uint32_t length = read_u32(xex.data(), xex.size(), layout.file_format_offset, &ok);
    if (!ok || length < 8 || (length - 8) % 8 != 0 || layout.file_format_offset + length > layout.header_size) {
        r_error = "unsupported XEX2 file format block";
        return false;
    }
    const uint32_t entry_count = (length - 8) / 8;
    uint64_t image_total = 0;
    for (uint32_t i = 0; i < entry_count; ++i) {
        const size_t offset = layout.file_format_offset + 8 + (size_t)i * 8;
        const uint32_t data = read_u32(xex.data(), xex.size(), offset, &ok);
        const uint32_t zero = read_u32(xex.data(), xex.size(), offset + 4, &ok);
        if (!ok || (data | zero) == 0) {
            r_error = "malformed XEX2 compression block";
            return false;
        }
        r_blocks.data_bytes.push_back(data);
        r_blocks.zero_bytes.push_back(zero);
        image_total += (uint64_t)data + zero;
    }
    if (image_total > layout.image_size) {
        r_error = "XEX2 compression blocks exceed the image size";
        return false;
    }
    return true;
}

static inline bool rebuild_digests(std::vector<uint8_t> &xex, const Layout &layout,
        const std::vector<uint8_t> &image, std::string &r_error) {
    const size_t descriptors_offset = (size_t)layout.security_offset + 0x184;
    const size_t page_count = image.size() / layout.page_size;
    if (descriptors_offset + page_count * 24 > xex.size()) {
        r_error = "XEX2 page descriptor table is truncated";
        return false;
    }
    std::vector<uint8_t> descriptors(page_count * 24);
    uint8_t next_digest[20];
    memset(next_digest, 0, sizeof(next_digest));
    for (size_t page = page_count; page > 0; --page) {
        const size_t index = page - 1;
        const size_t descriptor = index * 24;
        const size_t existing_descriptor = descriptors_offset + descriptor;
        uint8_t flags[4];
        memcpy(flags, &xex[existing_descriptor], 4);
        memcpy(&descriptors[descriptor], flags, 4);
        memcpy(&descriptors[descriptor + 4], next_digest, 20);
        Sha1 sha;
        sha.update(&image[index * layout.page_size], layout.page_size);
        sha.update(&descriptors[descriptor], 24);
        sha.finish(next_digest);
    }
    memcpy(&xex[descriptors_offset], descriptors.data(), descriptors.size());
    memcpy(&xex[layout.security_offset + 0x114], next_digest, 20);

    /* The header digest covers the tail after the digest fields and the
     * prefix ending after the security block size/image size pair. */
    Sha1 header_sha;
    header_sha.update(&xex[layout.security_offset + 0x17C], layout.header_size - (layout.security_offset + 0x17C));
    header_sha.update(&xex[0], layout.security_offset + 8);
    uint8_t header_digest[20];
    header_sha.finish(header_digest);
    memcpy(&xex[layout.security_offset + 0x164], header_digest, 20);
    return true;
}

static inline bool patch_metadata(std::vector<uint8_t> &xex, const std::string &title_id,
        const std::string &title_name, const std::string &title_version, std::string &r_error) {
    uint32_t parsed_id = 0, parsed_version = 0;
    if (!validate_metadata(title_id, title_name, title_version, parsed_id, parsed_version, r_error)) return false;

    Layout layout;
    if (!read_layout(xex, layout, r_error)) return false;
    CompressionBlocks blocks;
    if (!read_compression_blocks(xex, layout, blocks, r_error)) return false;

    const size_t data_start = layout.header_size;
    size_t file_data_total = 0;
    for (size_t i = 0; i < blocks.data_bytes.size(); ++i) {
        file_data_total += blocks.data_bytes[i];
        file_data_total += blocks.zero_bytes[i];
    }
    size_t file_data_bytes = 0;
    for (size_t i = 0; i < blocks.data_bytes.size(); ++i) file_data_bytes += blocks.data_bytes[i];
    if (data_start + file_data_bytes > xex.size()) {
        r_error = "XEX2 image data is truncated";
        return false;
    }
    (void)file_data_total;

    /* Resource entry: u32 resource size, char name[8], u32 image address, u32 length. */
    bool ok = true;
    const uint32_t resource_size = read_u32(xex.data(), xex.size(), layout.resource_info_offset, &ok);
    if (!ok || resource_size < 20) {
        r_error = "XEX2 resource information is malformed";
        return false;
    }
    const uint32_t database_address = read_u32(xex.data(), xex.size(), layout.resource_info_offset + 12, &ok);
    const uint32_t database_length = read_u32(xex.data(), xex.size(), layout.resource_info_offset + 16, &ok);
    if (!ok || database_address < layout.image_base) {
        r_error = "XEX2 title database address is invalid";
        return false;
    }
    const size_t database_offset = (size_t)(database_address - layout.image_base);
    if (database_offset + database_length > layout.image_size || database_length < 102) {
        r_error = "XEX2 title database is outside the image";
        return false;
    }

    /* Expand the compressed image into memory. */
    std::vector<uint8_t> image(layout.image_size, 0);
    size_t source_offset = data_start;
    size_t image_offset = 0;
    for (size_t i = 0; i < blocks.data_bytes.size(); ++i) {
        memcpy(&image[image_offset], &xex[source_offset], blocks.data_bytes[i]);
        source_offset += blocks.data_bytes[i];
        image_offset += (size_t)blocks.data_bytes[i] + blocks.zero_bytes[i];
    }

    if (memcmp(&image[database_offset], "XDBF", 4) != 0) {
        r_error = "XEX2 title database magic is missing";
        return false;
    }
    if (memcmp(&image[database_offset + 84], "XSTR", 4) != 0) {
        r_error = "XEX2 title database string table is missing";
        return false;
    }
    bool db_ok = true;
    const uint16_t title_string_id = read_u16(image.data(), image.size(), database_offset + 98, &db_ok);
    const uint16_t old_name_length = read_u16(image.data(), image.size(), database_offset + 100, &db_ok);
    if (!db_ok || title_string_id != 0x8000 || (size_t)database_offset + 102 + old_name_length > image.size() ||
            (size_t)database_offset + 102 + old_name_length > (size_t)database_offset + database_length) {
        r_error = "XEX2 title database has an unexpected string table layout";
        return false;
    }

    const size_t new_database_length = 102 + title_name.size();
    if (database_offset + new_database_length > 0x800) {
        r_error = "title name does not fit inside the XEX title database page area";
        return false;
    }
    /* Reject a growing database that would overwrite non-zero image data. */
    if (new_database_length > database_length) {
        for (size_t i = (size_t)database_offset + database_length;
                i < database_offset + new_database_length; ++i) {
            if (image[i] != 0) {
                r_error = "title name growth would overwrite image data";
                return false;
            }
        }
    }
    std::vector<uint8_t> database(new_database_length, 0);
    memcpy(database.data(), &image[database_offset], new_database_length < database_length ?
            new_database_length : database_length);
    /* Update XSTR length (db+92), XSTR string-table entry length (db+56),
     * free-table content size (db+64) and the title string length. */
    write_u32(database, 92, (uint32_t)(18 + title_name.size()));
    write_u32(database, 56, (uint32_t)(18 + title_name.size()));
    const uint32_t content_bytes = (uint32_t)(34 + title_name.size());
    write_u32(database, 60, content_bytes);
    write_u32(database, 64, 0xFFFFFFFFu - content_bytes);
    write_u16(database, 100, (uint16_t)title_name.size());
    memcpy(&database[102], title_name.data(), title_name.size());
    if (new_database_length < database_length) {
        memset(&image[database_offset], 0, database_length);
    }
    memcpy(&image[database_offset], database.data(), database.size());

    /* Re-encode the image using the same block lengths as the template. */
    std::vector<uint8_t> file_data;
    file_data.reserve(file_data_bytes);
    image_offset = 0;
    for (size_t i = 0; i < blocks.data_bytes.size(); ++i) {
        file_data.insert(file_data.end(), image.begin() + image_offset,
                image.begin() + image_offset + blocks.data_bytes[i]);
        image_offset += (size_t)blocks.data_bytes[i] + blocks.zero_bytes[i];
    }
    if (file_data.size() != file_data_bytes) {
        r_error = "XEX2 image re-encoding changed the file size";
        return false;
    }

    /* Patch metadata in the header blocks and the resource entry. */
    write_u32(xex, layout.execution_info_offset + 4, parsed_version);
    write_u32(xex, layout.execution_info_offset + 12, parsed_id);
    char id_text[9];
    static const char hex[] = "0123456789ABCDEF";
    for (int i = 0; i < 8; ++i) id_text[i] = hex[(parsed_id >> (28 - i * 4)) & 0xF];
    id_text[8] = 0;
    memcpy(&xex[layout.resource_info_offset + 4], id_text, 8);
    write_u32(xex, layout.resource_info_offset + 16, (uint32_t)new_database_length);

    memcpy(&xex[data_start], file_data.data(), file_data.size());
    return rebuild_digests(xex, layout, image, r_error);
}

} // namespace xbox360_xex

#endif
