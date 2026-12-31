#include "esmylly.hh"
#include "skybox.hh"
#include "texture.hh"

#include "glad/gles2.h"
#include "SDL3/SDL.h"
#include "SDL3/SDL_main.h"
#include "stb_image.h"
#include "stb_image_resize2.h"
#include "stb_image_write.h"

#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

using namespace mly;

const int maxFaceSize = 16384;
// Above 90 stb keeps the colors at full resolution
const int jpgQuality = 95;

// In the order of Cubemap's faces
const char *faceNames[] = { "right", "left", "top", "bottom", "front", "back" };

struct Options
{
    std::string image;
    std::string format = "jpg";
    int faceSize = 0; // 0 = as converted
};

static bool parseOptions(int argc, char *argv[], Options &options)
{
    std::vector<std::string_view> positional;
    for (int i = 1; i < argc; ++i) {
        std::string_view arg = argv[i];
        if (arg == "--png" || arg == "--bmp")
            options.format = arg.substr(2);
        else if (arg.substr(0, 2) != "--")
            positional.push_back(arg);
        else if (arg != "--headless") // Handled by EsMylly
            return false;
    }
    if (positional.empty() || positional.size() > 2)
        return false;

    options.image = positional[0];
    if (positional.size() == 2) {
        char *end;
        long size = std::strtol(positional[1].data(), &end, 10);
        if (*end || size < 1 || size > maxFaceSize)
            return false;
        options.faceSize = static_cast<int>(size);
    }
    return true;
}

// Tightly packed RGB rows, from top to bottom
static std::vector<unsigned char> facePixels(const Cubemap &cubemap, int face, int size)
{
    std::vector<unsigned char> rgba = cubemap.readFace(face);
    std::vector<unsigned char> pixels;
    pixels.reserve(rgba.size() / 4 * 3);
    for (size_t i = 0; i < rgba.size(); i += 4)
        pixels.insert(pixels.end(), { rgba[i], rgba[i + 1], rgba[i + 2] });

    if (size == cubemap.size())
        return pixels;

    std::vector<unsigned char> resized(static_cast<size_t>(size) * static_cast<size_t>(size) * 3);
    if (!stbir_resize_uint8_srgb(pixels.data(), cubemap.size(), cubemap.size(), 0,
                                 resized.data(), size, size, 0, STBIR_RGB))
        throw std::runtime_error("Failed to resize a face");
    return resized;
}

static void saveImage(const std::string &path, const std::string &format,
                      const std::vector<unsigned char> &pixels, int size)
{
    int ok;
    if (format == "jpg")
        ok = stbi_write_jpg(path.c_str(), size, size, 3, pixels.data(), jpgQuality);
    else if (format == "png")
        ok = stbi_write_png(path.c_str(), size, size, 3, pixels.data(), size * 3);
    else
        ok = stbi_write_bmp(path.c_str(), size, size, 3, pixels.data());

    if (!ok)
        throw std::runtime_error("Failed to save " + path);
}

int main(int argc, char *argv[])
{
    Options options;
    if (!parseOptions(argc, argv, options)) {
        fprintf(stderr, "Usage: hdri2cube [--png | --bmp] [--headless] <image.hdr> [face size, 1-%d]\n", maxFaceSize);
        return EXIT_FAILURE;
    }

    try {
        // Skybox would also take an 8-bit image, but those are tone mapped already
        if (!stbi_is_hdr(options.image.c_str()))
            throw std::runtime_error("Not a readable Radiance .hdr image: " + options.image);

        EsMylly gl(argc, argv);
        // An absolute path, or it would be searched from the assets
        Skybox skybox(std::filesystem::absolute(options.image).string());
        const Cubemap &cubemap = skybox.cubemap();

        int size = options.faceSize ? options.faceSize : cubemap.size();
        std::string name = std::filesystem::path(options.image).stem().string();
        for (int i = 0; i < 6; ++i) {
            std::vector<unsigned char> pixels = facePixels(cubemap, i, size);
            // E.g. for an image larger than the GPU's texture size limit
            if (GLenum error = glGetError())
                throw std::runtime_error("Conversion failed with OpenGL error " + std::to_string(error));

            std::string path = name + "_" + faceNames[i] + "." + options.format;
            saveImage(path, options.format, pixels, size);
            printf("%s (%dx%d)\n", path.c_str(), size, size);
        }
    } catch (const std::exception &e) {
        fprintf(stderr, "%s\n", e.what());
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}
