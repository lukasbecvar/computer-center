#include "storage/file_types.hpp"
#include <algorithm>
#include <cctype>
#include <unordered_map>

namespace computer_center::storage
{
    namespace
    {
        constexpr std::size_t kMaxExtensionLength = 12;

        using Table = std::unordered_map<std::string_view, FileCategory>;

        const Table& table()
        {
            static const Table instance = []
            {
                Table result;
                const auto add = [&result](FileCategory category, std::initializer_list<std::string_view> extensions)
                {
                    for (const auto extension : extensions)
                    {
                        result.emplace(extension, category);
                    }
                };
                add(FileCategory::Video, {"mp4", "mkv", "avi", "mov", "webm", "wmv", "flv", "m4v", "mpg", "mpeg", "m2ts", "mts", "vob", "ogv", "3gp", "divx"});
                add(FileCategory::Image, {"jpg", "jpeg", "png", "gif", "bmp", "webp", "svg", "tif", "tiff", "heic", "heif", "avif", "jxl", "ico", "psd", "xcf", "kra", "raw", "cr2", "cr3", "nef", "arw", "dng", "orf",
                    "rw2", "dds", "tga", "exr", "hdr", "blend"});
                add(FileCategory::Audio, {"mp3", "flac", "wav", "ogg", "oga", "opus", "m4a", "aac", "wma", "aiff", "aif", "alac", "ape", "mid", "midi", "mka"});
                add(FileCategory::Archive, {"zip", "tar", "gz", "tgz", "bz2", "tbz2", "xz", "txz", "zst", "7z", "rar", "lz4", "lzma", "lz", "br", "cab", "epk", "eix", "pak", "vpk", "bsa", "ba2", "wad", "pck"});
                add(FileCategory::Document, {"pdf", "doc", "docx", "odt", "rtf", "txt", "md", "markdown", "epub", "mobi", "azw3", "djvu", "xls", "xlsx", "ods", "csv", "tsv", "ppt", "pptx", "odp", "tex", "ps", "log", "rst"});
                add(FileCategory::Code, {"c", "h", "cc", "cpp", "cxx", "hpp", "hh", "hxx", "cs", "java", "kt", "kts", "scala", "go", "rs", "py", "pyc", "pyi", "ipynb", "rb", "php", "phtml", "twig",
                    "js", "mjs", "cjs", "jsx", "ts", "tsx", "vue", "svelte", "html", "htm", "css", "scss", "sass", "less", "json", "yaml", "yml", "toml", "xml", "ini", "conf", "cfg", "sh", "bash", "zsh", "fish",
                    "ps1", "bat", "lua", "pl", "pm", "swift", "dart", "r", "jl", "hs", "ml", "ex", "exs", "erl", "clj", "asm", "s", "cmake", "mk", "gradle", "map", "patch", "diff", "quest", "glsl", "hlsl", "wasm"});
                add(FileCategory::Executable, {"so", "a", "o", "ko", "exe", "dll", "msi", "deb", "rpm", "appimage", "snap", "flatpak", "apk", "jar", "class", "bin", "run", "elf", "dylib", "sys", "rlib", "rmeta", "lib", "obj", "pdb"});
                add(FileCategory::DiskImage, {"iso", "img", "qcow2", "qcow", "vdi", "vmdk", "vhd", "vhdx", "raw", "ova", "squashfs", "sfs", "erofs", "dmg", "wim"});
                add(FileCategory::Database, {"db", "sqlite", "sqlite3", "db3", "mdb", "accdb", "sql", "ibd", "myd", "myi", "frm", "ldb", "sst", "parquet", "wal", "dump"});
                return result;
            }();
            return instance;
        }
    }

    const char* categoryName(FileCategory category) noexcept
    {
        switch (category)
        {
            case FileCategory::Video: return "Video";
            case FileCategory::Image: return "Images";
            case FileCategory::Audio: return "Audio";
            case FileCategory::Archive: return "Archives";
            case FileCategory::Document: return "Documents";
            case FileCategory::Code: return "Code";
            case FileCategory::Executable: return "Programs";
            case FileCategory::DiskImage: return "Disk images";
            case FileCategory::Database: return "Databases";
            case FileCategory::Other: return "Other";
        }
        return "Other";
    }

    std::string fileExtension(std::string_view name)
    {
        const auto extract = [](std::string_view text) -> std::string_view
        {
            const auto dot = text.rfind('.');
            // hidden files such as .bashrc have no extension
            return dot == std::string_view::npos || dot == 0 || dot + 1 == text.size() ? std::string_view{} : text.substr(dot + 1);
        };
        auto extension = extract(name);
        // versioned libraries: libfoo.so.1.2.3
        if (!extension.empty() && std::all_of(extension.begin(), extension.end(), [](unsigned char c) { return std::isdigit(c) != 0; }))
        {
            const auto so = name.find(".so.");
            extension = so != std::string_view::npos && so > 0 ? std::string_view("so") : std::string_view{};
        }
        if (extension.empty() || extension.size() > kMaxExtensionLength)
        {
            return {};
        }
        std::string result;
        result.reserve(extension.size());
        for (const char c : extension)
        {
            const auto value = static_cast<unsigned char>(c);
            if (std::isalnum(value) == 0 && c != '_' && c != '-' && c != '+')
            {
                return {};
            }
            result.push_back(static_cast<char>(std::tolower(value)));
        }
        return result;
    }

    FileCategory categoryForExtension(std::string_view extension)
    {
        const auto it = table().find(extension);
        return it != table().end() ? it->second : FileCategory::Other;
    }
}
