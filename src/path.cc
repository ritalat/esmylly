#include "path.hh"

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>
#include <string_view>

namespace mly {

const Path BASE_DIR = [](){
    const char *env = getenv("ESMYLLY_DATADIR");
    if (env)
        return env;
    return ".";
}();

Path datadir()
{
    return BASE_DIR;
}

Path assetdir()
{
    return BASE_DIR / "assets";
}

Path shaderdir()
{
    return BASE_DIR / "shaders";
}

Path getPath(std::string_view file)
{
    return datadir() / file;
}

Path getAssetPath(std::string_view file)
{
    return assetdir() / file;
}

Path getShaderPath(std::string_view file)
{
    return shaderdir() / file;
}

std::string slurpFile(const Path &path)
{
    std::ifstream stream(path);

    if (!stream)
        throw std::runtime_error("Failed to read file: " + path.string());

    return std::string( (std::istreambuf_iterator<char>(stream)),
                        (std::istreambuf_iterator<char>()) );
}

} // namespace mly
