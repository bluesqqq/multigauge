#include <multigauge/package/Manager.h>

#include "../AppPaths.h"

#include <multigauge/io/FileSystem.h>
#include <multigauge/io/Base64.h>
#include <multigauge/io/Logger.h>
#include <multigauge/utils/Json.h>
#include <multigauge/utils/Text.h>

#include <algorithm>
#include <multigauge/gauge/GaugeFace.h>
#include <cctype>
#include <string_view>
#include <utility>
#include <vector>

namespace mg::package {

namespace {

constexpr const char* TAG = "PackageManager";
constexpr std::size_t maxAssetCount = 16;
constexpr std::size_t maxAssetEncodedBytes = 64 * 1024;
constexpr std::size_t maxPackageAssetBytes = 128 * 1024;

using mg::json::getStringMember;

struct LibraryIndexPackage {
    std::string id;
    std::string name;
    std::string author;
};

bool writePackageEntry(json::ArrayWriter& writer, const LibraryIndexPackage& package) {
    return writer.writeObject([&](json::ObjectWriter& object) {
        return object.write("id", package.id) && object.write("name", package.name) && object.write("author", package.author);
    });
}

bool isSupportedAssetMediaType(std::string_view value) {
    return value == "image/png" || value == "image/jpeg" || value == "image/bmp";
}

struct AssetMetadata {
    std::string name;
    std::string mediaType;
};

bool readAssetMetadata(json::Reader assets, std::vector<AssetMetadata>& out, std::string& error) {
    if (!assets.valid()) return true;
    if (!assets.isArray() || assets.size() > maxAssetCount) {
        error = "Package assets must be an array with at most " + std::to_string(maxAssetCount) + " entries";
        return false;
    }

    std::vector<AssetMetadata> metadata;
    metadata.reserve(assets.size());
    std::size_t totalEncodedBytes = 0;
    for (std::size_t index = 0; index < assets.size(); ++index) {
        const json::Reader asset = assets.element(index);
        AssetMetadata entry;
        std::string_view data;
        if (!asset.isObject() || asset.size() != 3 ||
            !getStringMember(asset, "name", entry.name) || !utils::isSafeFileName(entry.name) ||
            !getStringMember(asset, "mediaType", entry.mediaType) || !isSupportedAssetMediaType(entry.mediaType) ||
            !asset.member("data").read(data) || data.empty() || data.size() > maxAssetEncodedBytes) {
            error = "Package contains an invalid embedded asset";
            return false;
        }
        if (std::any_of(metadata.begin(), metadata.end(), [&](const AssetMetadata& other) {
                return other.name == entry.name;
            })) {
            error = "Package contains duplicate asset names";
            return false;
        }
        totalEncodedBytes += data.size();
        if (totalEncodedBytes > maxPackageAssetBytes) {
            error = "Package embedded assets exceed the size limit";
            return false;
        }
        std::vector<uint8_t> decoded;
        if (!io::base64Decode(data, decoded) || decoded.empty()) {
            error = "Package contains invalid embedded asset data";
            return false;
        }
        metadata.push_back(std::move(entry));
    }
    out = std::move(metadata);
    return true;
}

bool readInstalledAssetMetadata(json::Reader assets, std::vector<AssetMetadata>& out) {
    if (!assets.valid()) return true;
    if (!assets.isArray() || assets.size() > maxAssetCount) return false;
    std::vector<AssetMetadata> metadata;
    metadata.reserve(assets.size());
    for (std::size_t index = 0; index < assets.size(); ++index) {
        const json::Reader asset = assets.element(index);
        AssetMetadata entry;
        if (!asset.isObject() || asset.size() != 2 ||
            !getStringMember(asset, "name", entry.name) || !utils::isSafeFileName(entry.name) ||
            !getStringMember(asset, "mediaType", entry.mediaType) || !isSupportedAssetMediaType(entry.mediaType)) {
            return false;
        }
        metadata.push_back(std::move(entry));
    }
    out = std::move(metadata);
    return true;
}

bool encodeAsset(const std::vector<uint8_t>& bytes, std::string& out) {
    out.resize(io::base64EncodedSize(bytes.size()));
    std::size_t encodedLength = 0;
    if (!io::base64Encode(bytes.data(), bytes.size(), out.data(), out.size(), encodedLength)) return false;
    out.resize(encodedLength);
    return true;
}

bool containsString(const std::vector<std::string>& values, const std::string& value) {
    return std::find(values.begin(), values.end(), value) != values.end();
}

std::string uniqueDisplayName(const std::string& name, const std::vector<std::string>& usedNames) {
    if (!containsString(usedNames, name)) {
        return name;
    }

    std::size_t suffix = 2;
    while (true) {
        const std::string candidate = name + " (" + std::to_string(suffix++) + ")";
        if (!containsString(usedNames, candidate)) {
            return candidate;
        }
    }
}

bool removeTree(io::FileSystem& fs, const std::string& path, io::Logger* logger, bool keepMarkerUntilEmpty = false) {
    if (!fs.exists(path)) {
        return true;
    }

    std::vector<std::string> directories;
    std::vector<std::string> files;
    if (!fs.listDirectories(path, directories) || !fs.listFiles(path, files)) {
        if (logger) logger->log(io::LogLevel::Error, TAG, "removeTree: cannot list %s", path.c_str());
        return false;
    }
    for (const auto& file : files) {
        if (keepMarkerUntilEmpty && file == ".installing") continue;
        const auto filePath = paths::joinPath(path, file);
        if (!fs.remove(filePath)) {
            if (logger) logger->log(io::LogLevel::Error, TAG, "removeTree: cannot remove file %s", filePath.c_str());
            return false;
        }
    }
    for (const auto& directory : directories) {
        if (!removeTree(fs, paths::joinPath(path, directory), logger)) return false;
    }

    if (keepMarkerUntilEmpty) {
        const auto marker = paths::joinPath(path, ".installing");
        if (fs.exists(marker) && !fs.remove(marker)) return false;
    }
    if (fs.remove(path)) return true;
    if (logger) logger->log(io::LogLevel::Error, TAG, "removeTree: cannot remove directory %s", path.c_str());
    return false;
}

// Before manifest publication this directory belongs exclusively to this
// attempt. Cleanup is best effort: its durable marker permits a boot retry.
struct Installation {
    io::FileSystem& fs;
    std::string root;
    std::string manifest;
    io::Logger* logger;
    bool committed = false;
    ~Installation() {
        if (!committed) try {
            // A backend can report a late rename error after publication.
            // Never remove a directory whose commit marker is already visible.
            if (!fs.exists(manifest)) (void)removeTree(fs, root, logger, true);
        } catch (...) {}
    }
};

Result readJsonFile(io::FileSystem& fs, const std::string& path, const ResourcePolicy& policy, io::Logger* logger) {
    if (!fs.exists(path)) {
        if (logger) logger->log(io::LogLevel::Warn, TAG, "readJsonFile: missing %s", path.c_str());
        return Error("File not found");
    }

    if (logger) logger->log(io::LogLevel::Debug, TAG, "readJsonFile: reading %s", path.c_str());

    json::Document json;
    if (!mg::json::readJsonFile(fs, path, json, policy.maxDocumentBytes, policy.maxJsonDepth)) {
        if (logger) logger->log(io::LogLevel::Warn, TAG, "readJsonFile: invalid JSON in %s", path.c_str());
        return Error("Invalid JSON");
    }

    if (logger) logger->log(io::LogLevel::Debug, TAG, "readJsonFile: parsed %s", path.c_str());
    Result result = OkObject();
    result.data = std::move(json);
    return result;
}

std::string slugify(const std::string& name) {
    std::string out;
    bool lastHyphen = false;

    for (unsigned char c : name) {
        if (std::isalnum(c)) {
            out.push_back(static_cast<char>(std::tolower(c)));
            lastHyphen = false;
        } else if (!out.empty() && !lastHyphen) {
            out.push_back('-');
            lastHyphen = true;
        }
    }

    while (!out.empty() && out.back() == '-') {
        out.pop_back();
    }

    if (out.empty()) out = "face";
    return out;
}

std::string uniqueSlug(const std::string& name, std::vector<std::string>& usedIds) {
    const std::string base = slugify(name);
    std::string candidate = base;
    int suffix = 2;

    while (containsString(usedIds, candidate)) {
        candidate = base + "-" + std::to_string(suffix++);
    }

    usedIds.push_back(candidate);
    return candidate;
}

} // namespace

Manager::Manager(io::FileSystem& fs, std::string dataRoot, const ValueRegistry& values, ResourcePolicy policy, io::Logger* logger)
    : policy_(policy), values_(values), fs(fs), dataRoot(std::move(dataRoot)), logger_(logger) {}

std::vector<Manager::PackageRecord> Manager::readInstalledPackages(const std::vector<std::string>& packageIds) const {
    std::vector<PackageRecord> installedPackages;
    for (const auto& packageId : packageIds) {
        if (!utils::isSafeId(packageId)) {
            if (logger_) logger_->log(io::LogLevel::Warn, TAG, "rebuildLibrary: skipping unsafe package id %s", packageId.c_str());
            continue;
        }

        const auto root = paths::packagePath(dataRoot, packageId);
        const auto marker = paths::joinPath(root, ".installing");
        if (fs.exists(marker)) {
            if (!fs.exists(paths::manifestPath(dataRoot, packageId))) {
                (void)removeTree(fs, root, logger_, true);
                continue;
            }
            (void)fs.remove(marker);
        }

        json::Document manifest;
        if (!mg::json::readJsonFile(fs, paths::manifestPath(dataRoot, packageId), manifest, policy_.maxDocumentBytes, policy_.maxJsonDepth) || !manifest.root().isObject()) {
            if (logger_) logger_->log(io::LogLevel::Warn, TAG, "rebuildLibrary: skipping invalid manifest for %s", packageId.c_str());
            continue;
        }

        PackageRecord record;
        record.summary.id = packageId;
        if (!getStringMember(manifest.root(), "name", record.name) ||
            !getStringMember(manifest.root(), "author", record.summary.author)) {
            if (logger_) logger_->log(io::LogLevel::Warn, TAG, "rebuildLibrary: skipping manifest missing package fields for %s", packageId.c_str());
            continue;
        }

        record.summary.name = record.name;
        (void)getStringMember(manifest.root(), "description", record.summary.description);

        const json::Reader facesValue = json::getArrayMember(manifest.root(), "faces");
        if (!facesValue.valid()) {
            if (logger_) logger_->log(io::LogLevel::Warn, TAG, "rebuildLibrary: skipping manifest missing faces for %s", packageId.c_str());
            continue;
        }

        record.faces.reserve(facesValue.size());
        for (std::size_t index = 0; index < facesValue.size(); ++index) {
            const json::Reader faceEntry = facesValue.element(index);
            if (!faceEntry.isObject()) {
                if (logger_) logger_->log(io::LogLevel::Warn, TAG, "rebuildLibrary: skipping non-object face entry for %s", packageId.c_str());
                continue;
            }

            FaceSummary face;
            if (!getStringMember(faceEntry, "id", face.id) ||
                !getStringMember(faceEntry, "name", face.name)) {
                if (logger_) logger_->log(io::LogLevel::Warn, TAG, "rebuildLibrary: skipping invalid face entry for %s", packageId.c_str());
                continue;
            }

            record.faces.push_back(std::move(face));
        }

        installedPackages.push_back(std::move(record));
    }

    sortCache(installedPackages);
    return installedPackages;
}

void Manager::sortCache(std::vector<PackageRecord>& cache) {
    std::sort(cache.begin(), cache.end(), [](const auto& a, const auto& b) {
        return a.summary.id < b.summary.id;
    });
}

void Manager::rebuildDisplayNames(std::vector<PackageRecord>& cache) {
    std::vector<std::string> usedNames;
    usedNames.reserve(cache.size());

    for (auto& package : cache) {
        package.summary.name = uniqueDisplayName(package.name, usedNames);
        usedNames.push_back(package.summary.name);
    }
}

bool Manager::refreshCacheFromDisk() const {
    if (logger_) logger_->log(io::LogLevel::Info, TAG, "refreshCacheFromDisk: scanning installed manifests");
    const auto root = paths::packagesRootPath(dataRoot);
    std::vector<std::string> packageIds;
    if (!fs.listDirectoriesIfPresent(root, packageIds)) {
        if (logger_) logger_->log(io::LogLevel::Warn, TAG, "refreshCacheFromDisk: cannot enumerate package storage");
        return false;
    }

    auto nextCache = readInstalledPackages(packageIds);
    rebuildDisplayNames(nextCache);
    cache.swap(nextCache);
    cacheReady = true;
    if (logger_) logger_->log(io::LogLevel::Info, TAG, "refreshCacheFromDisk: cached %u packages", static_cast<unsigned>(cache.size()));
    return true;
}

bool Manager::writeLibraryIndexFromCache() const {
    if (!cacheReady) {
        if (logger_) logger_->log(io::LogLevel::Warn, TAG, "writeLibraryIndexFromCache: cache not ready");
        return false;
    }

    json::Document document = json::object();
    json::Writer writer = document.writer();
    if (!writer.writeObject([&](json::ObjectWriter& object) { return object.writeArray("packages", [&](json::ArrayWriter& packages) {
        for (const auto& entry : cache) {
            if (!writePackageEntry(packages, {entry.summary.id, entry.summary.name, entry.summary.author})) return false;
        }
        return true;
    }); })) return false;
    const auto path = paths::libraryPath(dataRoot);
    const auto temporary = path + ".tmp";
    return fs.writeText(temporary, document.toString()) && fs.rename(temporary, path);
}

bool Manager::listPackages(std::vector<PackageSummary>& out) const {
    if (!cacheReady) {
        if (logger_) logger_->log(io::LogLevel::Warn, TAG, "listPackages: cache not ready");
        return false;
    }

    out.clear();
    out.reserve(cache.size());
    for (const auto& entry : cache) {
        out.push_back(entry.summary);
    }

    if (logger_) logger_->log(io::LogLevel::Info, TAG, "listPackages: packages=%u", static_cast<unsigned>(out.size()));
    return true;
}

Result Manager::getPackage(const std::string& packageId) const {
    if (!utils::isSafeId(packageId)) {
        return Error("Invalid package id");
    }

    if (logger_) logger_->log(io::LogLevel::Info, TAG, "getPackage: packageId=%s", packageId.c_str());
    return readJsonFile(fs, paths::manifestPath(dataRoot, packageId), policy_, logger_);
}

bool Manager::listFaces(const std::string& packageId, std::vector<FaceSummary>& out) const {
    if (!utils::isSafeId(packageId)) {
        if (logger_) logger_->log(io::LogLevel::Warn, TAG, "listFaces: invalid package id %s", packageId.c_str());
        return false;
    }

    if (!cacheReady) {
        if (logger_) logger_->log(io::LogLevel::Warn, TAG, "listFaces: cache not ready for %s", packageId.c_str());
        return false;
    }

    const auto it = std::lower_bound(cache.begin(), cache.end(), packageId, [](const PackageRecord& record, const std::string& id) {
        return record.summary.id < id;
    });
    if (it == cache.end() || it->summary.id != packageId) {
        if (logger_) logger_->log(io::LogLevel::Warn, TAG, "listFaces: cache miss for %s", packageId.c_str());
        return false;
    }

    out.clear();
    out.reserve(it->faces.size());
    for (const auto& face : it->faces) {
        out.push_back(face);
    }

    if (logger_) logger_->log(io::LogLevel::Info, TAG, "listFaces: packageId=%s faces=%u", packageId.c_str(), static_cast<unsigned>(it->faces.size()));
    return true;
}

bool Manager::offsetFace(
    std::string_view packageId,
    std::string_view faceId,
    int offset,
    FaceSummary& out
) const {
    if (!utils::isSafeId(packageId) || !utils::isSafeId(faceId) || !cacheReady) return false;

    const auto package = std::lower_bound(cache.begin(), cache.end(), packageId, [](const PackageRecord& record, std::string_view id) {
        return record.summary.id < id;
    });
    if (package == cache.end() || package->summary.id != packageId || package->faces.empty()) return false;

    const auto current = std::find_if(package->faces.begin(), package->faces.end(), [&](const FaceSummary& face) {
        return face.id == faceId;
    });
    if (current == package->faces.end()) return false;

    const auto count = static_cast<int>(package->faces.size());
    const auto index = static_cast<int>(std::distance(package->faces.begin(), current));
    const auto next = (index + offset % count + count) % count;
    out = package->faces[static_cast<std::size_t>(next)];
    return true;
}

Result Manager::getFace(const std::string& packageId, const std::string& faceId) const {
    if (!utils::isSafeId(packageId) || !utils::isSafeId(faceId)) {
        return Error("Invalid face id");
    }

    if (!fs.exists(paths::manifestPath(dataRoot, packageId))) return Error("Package not committed");
    const std::string path = paths::facePath(dataRoot, packageId, faceId);
    if (logger_) logger_->log(io::LogLevel::Info, TAG, "getFace: packageId=%s faceId=%s path=%s", packageId.c_str(), faceId.c_str(), path.c_str());
    return readJsonFile(fs, path, policy_, logger_);
}

bool validatePackageDocument(json::Reader input, std::vector<AssetMetadata>& assets, std::string& error, const ResourcePolicy& policy) {
    if (!input.isObject()) {
        error = "Invalid package JSON";
        return false;
    }

    const char* requiredKeys[] = {"name", "faces"};
    for (const char* key : requiredKeys) {
        if (!input.member(key).valid()) {
            error = std::string("Package JSON is missing required field: ") + key;
            return false;
        }
    }

    const std::size_t expectedSize = 2 + input.member("author").valid() +
                                     input.member("description").valid() + input.member("assets").valid();
    if (input.size() != expectedSize) {
        error = "Package JSON contains unsupported fields";
        return false;
    }

    std::string_view name;
    std::string_view author;
    std::string_view description;
    if (!input.member("name").read(name) || name.empty()) {
        error = "Package name must be a non-empty string";
        return false;
    }

    if (input.member("author").valid() && !input.member("author").read(author)) {
        error = "Package author must be a string";
        return false;
    }

    if (input.member("description").valid() && !input.member("description").read(description)) {
        error = "Package description must be a string";
        return false;
    }

    const json::Reader faces = input.member("faces");
    if (!faces.isArray() || faces.size() == 0) {
        error = "Package must contain at least one face";
        return false;
    }

    for (std::size_t index = 0; index < faces.size(); ++index) {
        const json::Reader faceEntry = faces.element(index);
        if (!faceEntry.isObject()) {
            error = "Face entries must be objects";
            return false;
        }

        if (!faceEntry.member("name").valid() || !faceEntry.member("face").valid()) {
            error = "Face entries must contain name and face";
            return false;
        }

        if (faceEntry.size() != 2) {
            error = "Face entries contain unsupported fields";
            return false;
        }

        std::string_view faceName;
        if (!faceEntry.member("name").read(faceName) || faceName.empty()) {
            error = "Face name must be a non-empty string";
            return false;
        }

        if (!faceEntry.member("face").isObject()) {
            error = "Face payload must be an object";
            return false;
        }
        std::size_t bytes = 0;
        const auto size = json::measure(faceEntry.member("face"), bytes, policy.maxDocumentBytes, policy.maxJsonDepth);
        if (size != json::EncodeStatus::Ok) {
            error = size == json::EncodeStatus::TooLarge ? "Face exceeds installed document byte limit" :
                    size == json::EncodeStatus::TooDeep ? "Face exceeds JSON nesting limit" : "Invalid face payload";
            return false;
        }
    }

    if (!readAssetMetadata(input.member("assets"), assets, error)) {
        return false;
    }

    return true;
}

Result Manager::importPackage(const std::string& json) {
    if (logger_) logger_->log(io::LogLevel::Info, TAG, "importPackage: input bytes=%u", static_cast<unsigned>(json.size()));

    json::Document input = json::parse(json, policy_.maxJsonDepth);
    if (!input.valid() || !input.root().isObject()) {
        if (logger_) logger_->log(io::LogLevel::Error, TAG, "importPackage: invalid package JSON");
        return Error("Invalid package JSON");
    }

    return importPackage(input.root());
}

Result Manager::importPackage(json::Reader input) {
    std::string validationError;
    std::vector<AssetMetadata> assetMetadata;
    if (!validatePackageDocument(input, assetMetadata, validationError, policy_)) {
        if (logger_) logger_->log(io::LogLevel::Error, TAG, "importPackage: %s", validationError.c_str());
        return Error(validationError);
    }

    std::string packageName;
    std::string packageAuthor;
    std::string packageDescription;

    if (!getStringMember(input, "name", packageName)) {
        if (logger_) logger_->log(io::LogLevel::Error, TAG, "importPackage: missing required package fields");
        return Error("Package JSON is missing required fields");
    }
    (void)getStringMember(input, "author", packageAuthor);
    (void)getStringMember(input, "description", packageDescription);

    if (!cacheReady && !refreshCacheFromDisk()) {
        return Error("Cannot read installed package cache");
    }

    std::vector<std::string> usedPackageIds;
    const auto packagesRoot = paths::packagesRootPath(dataRoot);
    if (fs.exists(packagesRoot) && !fs.listDirectories(packagesRoot, usedPackageIds))
        return Error("Cannot inspect package storage");
    std::vector<std::string> occupiedFiles;
    if (fs.exists(packagesRoot) && !fs.listFiles(packagesRoot, occupiedFiles))
        return Error("Cannot inspect package storage");
    usedPackageIds.insert(usedPackageIds.end(), occupiedFiles.begin(), occupiedFiles.end());

    const std::string packageId = uniqueSlug(packageName, usedPackageIds);
    if (logger_) logger_->log(io::LogLevel::Info, TAG,
             "importPackage: packageId=%s name=%s faces=%u",
             packageId.c_str(),
             packageName.c_str(),
             static_cast<unsigned>(input.member("faces").size()));

    const std::string packageRoot = paths::packagePath(dataRoot, packageId);
    const auto marker = paths::joinPath(packageRoot, ".installing");
    auto claim = fs.create(marker);
    if (!claim.file) return Error("Cannot reserve installation storage");
    Installation installation{fs, packageRoot, paths::manifestPath(dataRoot, packageId), logger_};
    const bool markerFlushed = claim.file->flush();
    const bool markerClosed = claim.file->close();
    if (!markerFlushed || !markerClosed) return Error("Cannot persist installation marker");
    const json::Reader inputAssets = input.member("assets");
    for (std::size_t index = 0; index < assetMetadata.size(); ++index) {
        std::string_view encoded;
        if (!inputAssets.element(index).member("data").read(encoded)) {
            return Error("Invalid embedded asset");
        }

        std::vector<uint8_t> decoded;
        if (!io::base64Decode(encoded, decoded)) {
            return Error("Invalid embedded asset data");
        }

        const std::string path = paths::assetPath(dataRoot, packageId, paths::imagesDir, assetMetadata[index].name);
        if (!fs.writeBytes(path, decoded.data(), decoded.size())) {
            return Error("Failed to write embedded asset");
        }
    }

    std::vector<std::string> usedFaceIds;
    std::vector<FaceSummary> faceSummaries;
    const json::Reader inputFaces = input.member("faces");
    faceSummaries.reserve(inputFaces.size());
    json::Document manifest = json::object();
    json::Writer manifestWriter = manifest.writer();
    std::vector<std::pair<std::string, std::string>> manifestFaces;
    unsigned faceIndex = 0;
    for (std::size_t inputIndex = 0; inputIndex < inputFaces.size(); ++inputIndex) {
        const json::Reader faceValue = inputFaces.element(inputIndex);
        ++faceIndex;
        std::string faceName;
        (void)getStringMember(faceValue, "name", faceName);
        const json::Reader faceDocValue = json::getObjectMember(faceValue, "face");

        const std::string faceId = uniqueSlug(faceName, usedFaceIds);
        const std::string faceStoragePath = paths::facePath(dataRoot, packageId, faceId);
        std::string faceJson;
        if (json::encode(faceDocValue, faceJson, policy_.maxDocumentBytes, policy_.maxJsonDepth) != json::EncodeStatus::Ok)
            return Error("Invalid face payload");
        gauge::GaugeFace candidate(policy_);
        if (!candidate.load(faceDocValue, &values_)) return Error(candidate.loadError());
        faceSummaries.push_back(FaceSummary{faceId, faceName});
        if (logger_) logger_->log(io::LogLevel::Info, TAG,
                 "importPackage: face %u id=%s",
                 faceIndex,
                 faceId.c_str());
        if (logger_) logger_->log(io::LogLevel::Debug, TAG, "importPackage: writing face file %s (%u bytes)", faceStoragePath.c_str(), static_cast<unsigned>(faceJson.size()));
        if (!fs.writeText(faceStoragePath, faceJson)) {
            if (logger_) logger_->log(io::LogLevel::Error, TAG, "importPackage: failed to write face file %s", faceStoragePath.c_str());
            return Error("Failed to write face file");
        }

        manifestFaces.emplace_back(faceId, faceName);
    }

    if (!manifestWriter.writeObject([&](json::ObjectWriter& object) {
            return object.write("name", packageName) && object.write("author", packageAuthor) &&
                   object.write("description", packageDescription) &&
                   object.writeArray("assets", [&](json::ArrayWriter& assets) {
                       for (const auto& asset : assetMetadata) {
                           if (!assets.writeObject([&](json::ObjectWriter& entry) {
                                   return entry.write("name", asset.name) &&
                                          entry.write("mediaType", asset.mediaType);
                               }))
                               return false;
                       }
                       return true;
                   }) &&
                   object.writeArray("faces", [&](json::ArrayWriter& faces) {
                       for (const auto& face : manifestFaces) {
                           if (!faces.writeObject([&](json::ObjectWriter& entry) {
                                   return entry.write("id", face.first) && entry.write("name", face.second);
                               }))
                               return false;
                       }
                       return true;
                   });
        }))
        return Error("Failed to create package manifest");
    std::string manifestJson;
    if (json::encode(manifest.root(), manifestJson, policy_.maxDocumentBytes, policy_.maxJsonDepth) != json::EncodeStatus::Ok)
        return Error("Manifest exceeds installed document byte limit");
    if (logger_) logger_->log(io::LogLevel::Info, TAG, "importPackage: writing manifest %s (%u bytes)", paths::manifestPath(dataRoot, packageId).c_str(), static_cast<unsigned>(manifestJson.size()));
    if (!fs.writeText(paths::manifestPath(dataRoot, packageId) + ".tmp", manifestJson)) {
        if (logger_) logger_->log(io::LogLevel::Error, TAG, "importPackage: failed to write manifest");
        return Error("Failed to write package manifest");
    }

    PackageRecord newRecord;
    newRecord.name = packageName;
    newRecord.summary.id = packageId;
    newRecord.summary.name = packageName;
    newRecord.summary.author = packageAuthor;
    newRecord.summary.description = packageDescription;
    newRecord.faces = std::move(faceSummaries);

    // Prepare every allocating result/cache change before the commit point.
    auto nextCache = cache;
    const auto insertIt = std::lower_bound(nextCache.begin(), nextCache.end(), packageId,
        [](const PackageRecord& record, const std::string& id) { return record.summary.id < id; });
    nextCache.insert(insertIt, std::move(newRecord));
    rebuildDisplayNames(nextCache);
    auto success = OkObject();
    const auto manifestPath = paths::manifestPath(dataRoot, packageId);
    // Same-directory rename publishes only closed, flushed contents.
    if (!fs.rename(manifestPath + ".tmp", manifestPath) && !fs.exists(manifestPath))
        return Error("Failed to publish package");
    installation.committed = true;
    cache.swap(nextCache);
    try {
        (void)fs.remove(marker);
        if (!writeLibraryIndexFromCache() && logger_) logger_->log(io::LogLevel::Warn, TAG, "Index update deferred until rebuild");
    } catch (const std::bad_alloc&) {
        if (logger_) logger_->log(io::LogLevel::Warn, TAG, "Committed package; index update deferred until rebuild");
    }
    return success;

}

Result Manager::exportPackage(const std::string& packageId) const {
    if (!utils::isSafeId(packageId)) {
        return Error("Invalid package id");
    }

    if (logger_) logger_->log(io::LogLevel::Info, TAG, "exportPackage: packageId=%s", packageId.c_str());
    json::Document manifest;
    if (!mg::json::readJsonFile(fs, paths::manifestPath(dataRoot, packageId), manifest, policy_.maxDocumentBytes, policy_.maxJsonDepth) || !manifest.root().isObject()) {
        if (logger_) logger_->log(io::LogLevel::Warn, TAG, "exportPackage: manifest load failed for %s", packageId.c_str());
        return Error("Package not found");
    }

    const json::Reader facesValue = json::getArrayMember(manifest.root(), "faces");
    if (!facesValue.valid()) {
        return Error("Package manifest is invalid");
    }

    std::vector<AssetMetadata> assets;
    if (!readInstalledAssetMetadata(manifest.root().member("assets"), assets)) {
        return Error("Package manifest has invalid assets");
    }

    Result result = OkObject();
    std::string name, author, description;
    if (!getStringMember(manifest.root(), "name", name) || !getStringMember(manifest.root(), "author", author) || !getStringMember(manifest.root(), "description", description)) return Error("Package manifest is invalid");
    json::Writer writer = result.data.writer();
    if (!writer.writeObject([&](json::ObjectWriter& object) {
        return object.write("name", name) && object.write("author", author) &&
               object.write("description", description) &&
               object.writeArray("assets", [&](json::ArrayWriter& outputAssets) {
                   for (const auto& asset : assets) {
                       std::vector<uint8_t> bytes;
                       const std::string path = paths::assetPath(dataRoot, packageId, paths::imagesDir, asset.name);
                       if (!fs.readBytes(path, bytes, maxAssetEncodedBytes) || bytes.empty()) return false;
                       std::string encoded;
                       if (!encodeAsset(bytes, encoded)) return false;
                       if (!outputAssets.writeObject([&](json::ObjectWriter& output) {
                               return output.write("name", asset.name) &&
                                      output.write("mediaType", asset.mediaType) && output.write("data", encoded);
                           }))
                           return false;
                   }
                   return true;
               }) &&
               object.writeArray("faces", [&](json::ArrayWriter& outputFaces) {
    for (std::size_t index = 0; index < facesValue.size(); ++index) {
        const json::Reader faceEntry = facesValue.element(index);
        if (!faceEntry.isObject()) return false;

        std::string faceId;
        std::string faceName;
        if (!getStringMember(faceEntry, "id", faceId) ||
            !getStringMember(faceEntry, "name", faceName)) {
            return false;
        }

        json::Document faceDoc;
        const std::string facePath = paths::facePath(dataRoot, packageId, faceId);
        if (logger_) logger_->log(io::LogLevel::Debug, TAG, "exportPackage: reading face %s", facePath.c_str());
        if (!mg::json::readJsonFile(fs, facePath, faceDoc, policy_.maxDocumentBytes, policy_.maxJsonDepth) || !faceDoc.root().isObject()) {
            if (logger_) logger_->log(io::LogLevel::Warn, TAG, "exportPackage: face load failed for %s/%s", packageId.c_str(), faceId.c_str());
            return false;
        }

        if (!outputFaces.writeObject([&](json::ObjectWriter& faceOut) { return faceOut.write("name", faceName) && faceOut.write("face", faceDoc.root()); })) return false;
    }
                   return true;
               });
    })) return Error("Failed to export package");
    return result;
}

Result Manager::removePackage(const std::string& packageId) {
    if (!utils::isSafeId(packageId)) {
        return Error("Invalid package id");
    }

    if (logger_) logger_->log(io::LogLevel::Info, TAG, "removePackage: packageId=%s", packageId.c_str());
    const std::string packageRoot = paths::packagePath(dataRoot, packageId);
    if (!fs.exists(packageRoot)) {
        return Error("Package not found");
    }

    if (!cacheReady && !refreshCacheFromDisk()) {
        return Error("Cannot read installed package cache");
    }

    if (!removeTree(fs, packageRoot, logger_)) {
        return Error("Failed to remove package");
    }

    const auto it = std::lower_bound(cache.begin(), cache.end(), packageId, [](const PackageRecord& record, const std::string& id) {
        return record.summary.id < id;
    });
    if (it != cache.end() && it->summary.id == packageId) {
        cache.erase(it);
        rebuildDisplayNames(cache);
    }

    if (!writeLibraryIndexFromCache()) {
        return Error("Failed to update library index");
    }
    return OkObject();
}

bool Manager::rebuildLibrary() const {
    if (logger_) logger_->log(io::LogLevel::Info, TAG, "rebuildLibrary: full rescan");
    if (!refreshCacheFromDisk()) return false;
    try {
        if (!writeLibraryIndexFromCache() && logger_) logger_->log(io::LogLevel::Warn, TAG, "Index update deferred until rebuild");
    } catch (const std::bad_alloc&) {
        if (logger_) logger_->log(io::LogLevel::Warn, TAG, "Index update deferred until rebuild");
    }
    return true;
}

} // namespace mg::package
