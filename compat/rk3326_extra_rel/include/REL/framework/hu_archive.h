// Resolves named resources in the framework's loaded archive image (64-bit host / big-endian disc safe).
#ifndef REL_FRAMEWORK_HU_ARCHIVE_H
#ifdef __cplusplus
extern "C++" {
#endif
#define REL_FRAMEWORK_HU_ARCHIVE_H

extern "C" {
#include "dolphin/types.h"
#include "game/data.h"
#include <string.h>
#include "REL/framework/assertion.h"
}

void operator delete(void *allocation);

// Common interface for minigame resource containers that look up data by name.
class Archive {
public:
    virtual ~Archive() {}
    virtual void *Get(const char *name) = 0;
};

// Clears the archive's header and table bindings during construction and Load.
template<class Iterator, class Value>
inline void fillArchiveRange(Iterator first, Iterator last, const Value& value)
{
    for (; first != last; ++first) *first = value;
}

// Four-byte format field copied from the loaded archive header.
struct ArchiveFormat {
    unsigned char bytes[4];
};

// Additional header information retained when an archive image is loaded (32-bit disc words).
struct ArchiveMetadata {
    u32 words[2];
};

// Describes the consecutive resource and directory sections of a 32-bit big-endian archive image.
struct ArchiveHeader {
    u32 imageSize;
    u32 resourceSize;
    u32 relocationCount;
    u32 publicCount;
    u32 privateCount;
    ArchiveFormat format;
    ArchiveMetadata metadata;
};

// Locates one resource and its name within the loaded archive's two byte blocks.
struct ArchiveEntry {
    u32 resourceOffset;
    u32 nameOffset;
};

// Loads model-heap archive images and exposes their public resources to minigames.
class HuArchive : public Archive {
public:
    HuArchive(int dataNumber);
    virtual ~HuArchive();
    void Relocate();
    int GetPublicNum() const;
    void *GetPublic(int index) const;
    int Load(ArchiveHeader *image, int mode);
    const char *GetPublicName(int index) const;
    void *FindPublic(const char *name) const;
    virtual void *Get(const char *name);

private:
    ArchiveHeader header;
    char *resources;
    u32 *relocations;
    ArchiveEntry *publicEntries;
    ArchiveEntry *privateEntries;
    char *names;
    u32 directoryState[2];
    int initialized;
    void *image;
    ArchiveHeader *allocation;
    bool relocated;
};

#ifdef __cplusplus
}
#endif
#endif
