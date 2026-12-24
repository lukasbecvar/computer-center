#pragma once

#include <filesystem>
#include <fstream>
#include <string>
#include <unistd.h>

// a folder that disappears with the test
class TempDir
{
    public:
        TempDir()
        {
            std::string pattern = (std::filesystem::temp_directory_path() / "computer-center-XXXXXX").string();
            m_path = ::mkdtemp(pattern.data());
        }
        ~TempDir()
        {
            std::error_code error;
            for (std::filesystem::recursive_directory_iterator it(m_path, std::filesystem::directory_options::skip_permission_denied, error), end; !error && it != end; it.increment(error))
            {
                if (it->is_directory(error) && !it->is_symlink(error))
                {
                    std::filesystem::permissions(it->path(), std::filesystem::perms::owner_all, error);
                }
            }
            std::filesystem::remove_all(m_path, error);
        }
        TempDir(const TempDir&) = delete;
        TempDir& operator=(const TempDir&) = delete;

        [[nodiscard]] std::string str() const { return m_path.string(); }
        [[nodiscard]] std::filesystem::path operator/(const std::string& name) const { return m_path / name; }

        // creates the parent folders as well
        void write(const std::string& name, const std::string& content) const
        {
            std::filesystem::create_directories((m_path / name).parent_path());
            std::ofstream(m_path / name, std::ios::binary) << content;
        }

    private:
        std::filesystem::path m_path;
};
