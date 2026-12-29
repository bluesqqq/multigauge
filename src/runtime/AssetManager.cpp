#include <multigauge/runtime/AssetManager.h>

#include "../AppPaths.h"

#include <multigauge/io/Base64.h>
#include <multigauge/io/Logger.h>
#include <multigauge/utils/Json.h>
#include <multigauge/utils/Text.h>
#include <new>

namespace mg {

bool AssetManager::loadJson(const std::string &path, json::Document &out) {
    constexpr const char* TAG = "AssetManager::loadJson";

    if (logger_) logger_->log(io::LogLevel::Debug, TAG, "Reading gauge document: %s", path.c_str());

    std::vector<uint8_t> bytes;
    if (!fs->readBytes(path, bytes, json::DefaultJsonFileLimit)) {
        if (logger_) logger_->log(io::LogLevel::Error, TAG, "readBytes failed: %s", path.c_str());
        return false;
    }

    if (bytes.empty()) {
        if (logger_) logger_->log(io::LogLevel::Error, TAG, "empty file: %s", path.c_str());
        return false;
    }

    const std::string_view text(reinterpret_cast<const char*>(bytes.data()), bytes.size());
    out = json::parse(text);
    if (!out.valid()) {
        if (logger_) logger_->log(io::LogLevel::Error, TAG, "parse error: file=%s", path.c_str());
        return false;
    }

    if (logger_) logger_->log(io::LogLevel::Info, TAG, "Loaded gauge document: %s (%u bytes)", path.c_str(), (unsigned)bytes.size());
    return true;
}

bool AssetManager::writeAsset(std::string_view packageId, std::string_view name, std::string_view data) {
    constexpr const char* TAG = "AssetManager::writeAsset";
    if (!utils::isSafeId(packageId, true) || !utils::isSafeFileName(name) || data.empty() || data.size() > 64 * 1024) return false;

    std::vector<uint8_t> decoded;
    if (!io::base64Decode(data, decoded) || decoded.empty()) {
        if (logger_) logger_->log(io::LogLevel::Error, TAG, "Failed to decode asset: %.*s", static_cast<int>(name.size()), name.data());
        return false;
    }
    const std::string path = paths::assetPath(dataRoot, packageId, paths::imagesDir, name);
    if (!fs->writeBytes(path, decoded.data(), decoded.size())) return false;
    if (logger_) logger_->log(io::LogLevel::Debug, TAG, "Wrote asset '%s' (%u bytes)", path.c_str(), static_cast<unsigned>(decoded.size()));
    return true;
}

bool AssetManager::removeAsset(std::string_view packageId, std::string_view name) {
    if (!utils::isSafeId(packageId, true) || !utils::isSafeFileName(name)) return false;
    const std::string path = paths::assetPath(dataRoot, packageId, paths::imagesDir, name);
    return !fs->exists(path) || fs->remove(path);
}

bool AssetManager::loadImage(graphics::GraphicsContext& ctx, std::string_view packageId, const std::string& p, images::Image& out) {
    constexpr const char* TAG = "AssetManager::loadImage";
    try {

        if (!utils::isSafeId(packageId, true) || !utils::isSafeFileName(p)) {
            if (logger_) logger_->log(io::LogLevel::Error, TAG, "Invalid image asset name: %s", p.c_str());
            return false;
        }

        const std::string path = paths::assetPath(dataRoot, packageId, paths::imagesDir, p);

        if (!fs->exists(path)) {
            if (logger_) logger_->log(io::LogLevel::Error, TAG, "Image does not exist: %s", path.c_str());
            return false;
        }

        std::vector<uint8_t> data;
        if (!fs->readBytes(path, data, 64 * 1024) || data.empty()) {
            if (logger_) logger_->log(io::LogLevel::Error, TAG, "Failed to read image: %s", path.c_str());
            return false;
        }

        const auto nativeBpp = ctx.nativeImageBytesPerPixel();
        if (!nativeBpp || nativeBytes_ > policy_.maxNativeImageBytes) return false;
        const auto maxPixels = std::min({ctx.imageDecodeByteBudget() / sizeof(graphics::rgba),
            policy_.maxImageDecodeBytes / sizeof(graphics::rgba),
            (policy_.maxNativeImageBytes - nativeBytes_) / nativeBpp});
        images::ImageInfo info;
        if (!images::decodeImage(data.data(), data.size(), info, maxPixels, logger_)) {
            if (logger_) logger_->log(io::LogLevel::Error, TAG, "Failed to decode image: %s", path.c_str());
            return false;
        }

        out = ctx.createNativeImage(info.pixels.data(), info.width, info.height);

        if (out.empty()) {
            if (logger_) logger_->log(io::LogLevel::Error, TAG, "Failed to create native image: %s", path.c_str());
            return false;
        }

        nativeBytes_ += info.pixels.size() * nativeBpp;
        if (logger_) logger_->log(io::LogLevel::Info, TAG, "Image ready: %s (%d x %d)", path.c_str(), out.width, out.height);

        return true;
    } catch (const std::bad_alloc&) {
        if (logger_) logger_->log(io::LogLevel::Error, TAG, "Not enough memory to load image: %s", p.c_str());
        return false;
    }
}

}
