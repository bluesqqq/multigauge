#pragma once

#include <string_view>
#include <multigauge/ResourcePolicy.h>
#include <string>
#include <vector>

#include <multigauge/json/Json.h>

#include <multigauge/Result.h>

namespace mg::io {
class FileSystem;
class Logger;
}

namespace mg {

struct FaceSummary {
    std::string id;
    std::string name;
};

struct PackageSummary {
    std::string id;
    std::string name;
    std::string author;
    // Cached manifest metadata; refreshed by import/remove/rebuild, like name/author.
    std::string description;
};

} // namespace mg

namespace mg { class ValueRegistry; }

namespace mg::package {

/// Manages installed package storage under the configured data root.
class Manager {
public:
    /// Creates a package manager for `dataRoot`.
    /// @param fs File system used for package storage.
    /// @param dataRoot Base directory for package data.
    /// @param logger Optional borrowed sink, kept alive through manager destruction.
    Manager(io::FileSystem& fs, std::string dataRoot, const ValueRegistry& values, ResourcePolicy policy = {}, io::Logger* logger = nullptr);
    const ResourcePolicy& resourcePolicy() const noexcept { return policy_; }

    //----------[ QUERY ]----------//

    /// Copies cached package summaries into `out`.
    /// @param out Receives the cached package summaries. The vector is cleared first.
    /// @return True when the cache is ready and data was copied.
    bool listPackages(std::vector<PackageSummary>& out) const;

    /// Returns the stored manifest JSON for `packageId`.
    /// @param packageId Installed package id.
    /// @return Parsed `manifest.json` document, or an error result.
    Result getPackage(const std::string& packageId) const;

    /// Copies cached face summaries for `packageId` into `out`.
    /// @param packageId Installed package id.
    /// @param out Receives the cached face summaries. The vector is cleared first.
    /// @return True when the cache is ready and data was copied.
    bool listFaces(const std::string& packageId, std::vector<FaceSummary>& out) const;

    /// @brief Resolves a face relative to another face in the package's stored order.
    /// @param packageId Installed package identifier.
    /// @param faceId Current installed face identifier.
    /// @param offset Signed number of positions to move; the result wraps at either end.
    /// @param out Receives the selected face when this function returns true.
    /// @return False when the package cache or current face is unavailable.
    /// @note Identifier views are borrowed for this call only and are not retained.
    bool offsetFace(
        std::string_view packageId,
        std::string_view faceId,
        int offset,
        FaceSummary& out
    ) const;

    /// Returns the stored face JSON for `faceId` within `packageId`.
    /// @param packageId Installed package id.
    /// @param faceId Installed face id.
    /// @return Parsed `faces/<faceId>.json` document, or an error result.
    Result getFace(const std::string& packageId, const std::string& faceId) const;

    //----------[ MUTATION ]----------//

    /// Imports a package JSON payload into storage.
    /// @see docs/schemas/package.schema.json for the accepted document shape.
    /// @param json Package JSON to import.
    /// @return Imported package document, or an error result.
    Result importPackage(const std::string& json);

    /// Imports a package JSON payload into storage.
    /// @see docs/schemas/package.schema.json for the accepted document shape.
    /// @param package Package JSON to import.
    /// @return Imported package document, or an error result.
    Result importPackage(json::Reader package);

    /// Exports a package JSON payload from storage.
    /// @param packageId Installed package id.
    /// @return Exported package document, or an error result.
    Result exportPackage(const std::string& packageId) const;

    /// Removes the stored package for `packageId`.
    /// @param packageId Installed package id.
    /// @return Empty object on success, or an error result.
    Result removePackage(const std::string& packageId);

    //----------[ MAINTENANCE ]----------//
    /// Refreshes the installed package cache and attempts to persist the derived index.
    /// @return True when the cache is ready, even if writing library.json fails.
    /// @note A failed scan leaves any previous usable cache intact.
    bool rebuildLibrary() const;

private:
    struct PackageRecord {
        std::string name;
        PackageSummary summary;
        std::vector<FaceSummary> faces;
    };

    static void sortCache(std::vector<PackageRecord>& cache);
    static void rebuildDisplayNames(std::vector<PackageRecord>& cache);
    std::vector<PackageRecord> readInstalledPackages(const std::vector<std::string>& packageIds) const;

    bool refreshCacheFromDisk() const;
    bool writeLibraryIndexFromCache() const;

    ResourcePolicy policy_;
    const ValueRegistry& values_;
    io::FileSystem& fs;
    std::string dataRoot;
    io::Logger* logger_;
    mutable bool cacheReady = false;
    mutable std::vector<PackageRecord> cache;
};

} // namespace mg::package
