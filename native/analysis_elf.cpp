// Independent, read-only ELF header inventory. C++17, no target execution.
#include <array>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>

int main(int argc, char** argv) {
    try {
        if (argc != 2) throw std::runtime_error("one ELF file required");
        const std::filesystem::path path(argv[1]);
        if (!std::filesystem::is_regular_file(std::filesystem::symlink_status(path)))
            throw std::runtime_error("regular file required");
        const auto size = std::filesystem::file_size(path);
        if (size < 52 || size > 64u * 1024u * 1024u)
            throw std::runtime_error("file size outside scope");
        std::ifstream in(path, std::ios::binary);
        std::array<unsigned char, 64> b{};
        in.read(reinterpret_cast<char*>(b.data()), b.size());
        const auto n = static_cast<std::size_t>(in.gcount());
        if (n < 52 || b[0] != 127 || b[1] != 'E' || b[2] != 'L' || b[3] != 'F' ||
            (b[4] != 1 && b[4] != 2) || (b[5] != 1 && b[5] != 2) || b[6] != 1)
            throw std::runtime_error("invalid ELF identification");
        const bool wide = b[4] == 2, little = b[5] == 1;
        const unsigned header = wide ? 64 : 52;
        if (n < header) throw std::runtime_error("truncated header");
        auto get = [&](unsigned pos, unsigned count) {
            std::uint64_t value = 0;
            for (unsigned i = 0; i < count; ++i)
                value = (value << 8) | b[pos + (little ? count - 1 - i : i)];
            return value;
        };
        const auto type = get(16, 2), machine = get(18, 2);
        const auto phoff = get(wide ? 32 : 28, wide ? 8 : 4);
        const auto shoff = get(wide ? 40 : 32, wide ? 8 : 4);
        const unsigned p = wide ? 52 : 40;
        const auto phsize = get(p+2, 2), phnum = get(p+4, 2);
        const auto shsize = get(p+6, 2), shnum = get(p+8, 2), shstr = get(p+10, 2);
        if (get(20, 4) != 1 || get(p, 2) != header || phnum == 65535 ||
            shstr == 65535 || (shoff && !shnum) || (!shnum && shstr) ||
            (shnum && shstr >= shnum)) throw std::runtime_error("unsupported ELF header");
        auto table = [&](auto off, auto width, auto count, unsigned expected) {
            return !count || (width == expected && off >= header && off <= size && count <= (size-off)/width);
        };
        if (!table(phoff, phsize, phnum, wide ? 56 : 32) || !table(shoff, shsize, shnum, wide ? 64 : 40))
            throw std::runtime_error("invalid table range");
        std::cout << "{\"format\":\"ELF\",\"bits\":" << (wide ? 64 : 32)
                  << ",\"byte_order\":\"" << (little ? "little" : "big")
                  << "\",\"machine\":" << machine << ",\"object_type\":" << type
                  << ",\"program_header_count\":" << phnum << ",\"section_header_count\":" << shnum << "}\n";
        return 0;
    } catch (const std::exception&) {
        std::cerr << "ELF inventory rejected\n";
        return 2;
    }
}
