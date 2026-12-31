#include "core/Paths.h"

#include <stdexcept>
#include <string>
#include <fstream>

#include <SDL3/SDL.h>

namespace PATHS
{
    /*
     * SDL owns the string SDL_GetBasePath returns, so it is not freed here, and it already ends
     * in a separator. It is null when SDL cannot work the folder out, which leaves this empty
     * and makes FromExecutable hand back the path it was given.
     */
    std::string ExecutableDirectory()
    {
        const char* base = SDL_GetBasePath();
        return base ? std::string(base) : std::string();
    }

    std::vector<char> ReadFile(const std::string& filename)
    {
        const std::string filepathFromExecutable = PATHS::FromExecutable(filename);
        std::ifstream file(filepathFromExecutable, std::ios::ate | std::ios::binary);
        if (!file.is_open())
        {
            throw std::runtime_error("failed to open file: " + filepathFromExecutable);
        }
        const size_t fileSize = file.tellg();
        std::vector<char> buffer(fileSize);
        file.seekg(0);
        file.read(buffer.data(), fileSize);
        file.close();
        return buffer;
    }

    std::string FromExecutable(const std::string& relative)
    {
        const std::string directory = ExecutableDirectory();
        if (directory.empty())
        {
            return relative;
        }

        return directory + relative;
    }
}
