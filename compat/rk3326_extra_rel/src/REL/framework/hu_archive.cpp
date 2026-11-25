// Loads framework archive resources and resolves their public names (big-endian 32-bit disc image).
static const char rcsid[] = "$Id: hu_archive.cpp,v 1.22 2004/09/09 12:24:38 saf Exp $";

#include "REL/framework/hu_archive.h"
#include "be.h"
#undef NDEBUG
#include "PowerPC_EABI_Support/Msl/MSL_C/MSL_Common/assert.h"

#include <stdint.h>

HuArchive::HuArchive(int dataNumber)
{
    fillArchiveRange((signed char *)&header, (signed char *)&allocation, 0);
    allocation = static_cast<ArchiveHeader *>(fn_80008DD0(dataNumber, 0x10000000, 2));
    relocated = false;
    Load(allocation, 0);
}

HuArchive::~HuArchive() {}

void HuArchive::Relocate()
{
    if (resources && relocations && !relocated && header.relocationCount > 0) {
        u32 firstRel = be32(&relocations[0]);
        u32 firstVal = be32(resources + firstRel);
        u32 resBase32 = (u32)(uintptr_t)resources;
        if (firstVal < resBase32) {
            for (u32 index = 0; index < header.relocationCount; ++index) {
                u32 rel = be32(&relocations[index]);
                u32 val = be32(resources + rel);
                u32 *address = (u32 *)(resources + rel);
                *address = val + resBase32;
            }
            relocated = true;
        }
    }
}

int HuArchive::GetPublicNum() const
{
    return (int)header.publicCount;
}

void *HuArchive::GetPublic(int idx) const
{
    assert(idx >= 0 && idx <= GetPublicNum());
    return resources + be32(&publicEntries[idx].resourceOffset);
}

int HuArchive::Load(ArchiveHeader *loadedImage, int mode)
{
    (void)mode;
    fillArchiveRange((signed char *)&header, (signed char *)&allocation, 0);
    initialized = 1;
    header.imageSize = be32(&loadedImage->imageSize);
    header.resourceSize = be32(&loadedImage->resourceSize);
    header.relocationCount = be32(&loadedImage->relocationCount);
    header.publicCount = be32(&loadedImage->publicCount);
    header.privateCount = be32(&loadedImage->privateCount);
    header.format = loadedImage->format;
    header.metadata.words[0] = be32(&loadedImage->metadata.words[0]);
    header.metadata.words[1] = be32(&loadedImage->metadata.words[1]);
    u32 offset = 0;
    offset += (u32)sizeof(ArchiveHeader);
    if (header.resourceSize) {
        resources = (char *)loadedImage + offset;
        offset += header.resourceSize;
    }
    if (header.relocationCount) {
        relocations = (u32 *)((char *)loadedImage + offset);
        offset += header.relocationCount * (u32)sizeof(u32);
    }
    if (header.publicCount) {
        publicEntries = (ArchiveEntry *)((char *)loadedImage + offset);
        offset += header.publicCount * (u32)sizeof(ArchiveEntry);
    }
    if (header.privateCount) {
        privateEntries = (ArchiveEntry *)((char *)loadedImage + offset);
        offset += header.privateCount * (u32)sizeof(ArchiveEntry);
    }
    if (offset < header.imageSize) names = (char *)loadedImage + offset;
    image = loadedImage;
    Relocate();
    return 0;
}

const char *HuArchive::GetPublicName(int index) const
{
    if (index < 0 || header.publicCount <= (u32)index) {
        return 0;
    }
    return names + be32(&publicEntries[index].nameOffset);
}

void *HuArchive::FindPublic(const char *name) const
{
    ArchiveEntry *entries = publicEntries;
    char *nameTable = names;
    int entryCount = (int)header.publicCount;
    for (int index = 0; index < entryCount; ++index) {
        if (strcmp(nameTable + be32(&entries[index].nameOffset), name) == 0) {
            return GetPublic(index);
        }
    }
    return 0;
}

void *HuArchive::Get(const char *name)
{
    return FindPublic(name);
}
