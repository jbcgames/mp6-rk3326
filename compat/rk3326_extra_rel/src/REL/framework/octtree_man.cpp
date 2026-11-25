// Loads archived octree geometry and unpacks big-endian 32-bit disc records to native 64-bit structs.
static const char rcsid[] = "$Id: octtree_man.cpp,v 1.22 2004/09/09 12:24:38 saf Exp $";

#include "REL/framework/octtree_man.h"
#include "be.h"

extern "C" {
#include <stdio.h>
#include <string.h>
}

static inline float octreeBef32(const void *p)
{
    u32 raw = be32(p);
    float val;
    memcpy(&val, &raw, sizeof(val));
    return val;
}

struct DiskOctreeTriangle {
    u16 vertex[3];
    u16 color;
};

struct DiskOctreeVec3 {
    u32 x;
    u32 y;
    u32 z;
};

struct DiskOctreeNode {
    u32 triangleOffset;
    u32 triangleCount;
    u32 bounds[6];
    u32 children[8];
};

Octree::Octree(Archive *archiveResource) : archive(archiveResource)
{
    Archive *geometryArchive = getArchive();
    const DiskOctreeTriangle *rawTris =
        (const DiskOctreeTriangle *)geometryArchive->Get("TriangleTable");
    triangleCount = (long)(s32)be32(geometryArchive->Get("TriangleCount"));
    const DiskOctreeVec3 *rawVerts =
        (const DiskOctreeVec3 *)geometryArchive->Get("VertexTable");
    vertexCount = (long)(s32)be32(geometryArchive->Get("VertexCount"));
    const DiskOctreeNode *rawNodes =
        (const DiskOctreeNode *)geometryArchive->Get("OctTable");
    const u16 *rawTriIdx =
        (const u16 *)geometryArchive->Get("TriIdxTable");
    long octCount = (long)(s32)be32(geometryArchive->Get("OctCount"));

    if (triangleCount > 0 && rawTris != 0) {
        triangles = new OctreeTriangle[triangleCount];
        for (long i = 0; i < triangleCount; ++i) {
            triangles[i].vertex[0] = be16(&rawTris[i].vertex[0]);
            triangles[i].vertex[1] = be16(&rawTris[i].vertex[1]);
            triangles[i].vertex[2] = be16(&rawTris[i].vertex[2]);
            triangles[i].color = be16(&rawTris[i].color);
        }
    } else {
        triangles = 0;
    }

    if (vertexCount > 0 && rawVerts != 0) {
        vertices = new Vector3[vertexCount];
        for (long i = 0; i < vertexCount; ++i) {
            vertices[i].x = octreeBef32(&rawVerts[i].x);
            vertices[i].y = octreeBef32(&rawVerts[i].y);
            vertices[i].z = octreeBef32(&rawVerts[i].z);
        }
    } else {
        vertices = 0;
    }

    unsigned long maxTriIdx = 0;
    if (octCount > 0 && rawNodes != 0) {
        nodes = new OctreeDebugNode[octCount];
        for (long i = 0; i < octCount; ++i) {
            u32 triOfs = be32(&rawNodes[i].triangleOffset);
            u32 triCnt = be32(&rawNodes[i].triangleCount);
            nodes[i].triangleOffset = triOfs;
            nodes[i].triangleCount = triCnt;
            if ((unsigned long)triOfs + (unsigned long)triCnt > maxTriIdx) {
                maxTriIdx = (unsigned long)triOfs + (unsigned long)triCnt;
            }
            for (int b = 0; b < 6; ++b) {
                nodes[i].bounds[b] = octreeBef32(&rawNodes[i].bounds[b]);
            }
            for (int c = 0; c < 8; ++c) {
                u32 child = be32(&rawNodes[i].children[c]);
                if (child == 0xFFFFFFFFu || (long)child >= octCount) {
                    nodes[i].children[c] = 0;
                } else {
                    nodes[i].children[c] = &nodes[child];
                }
            }
        }
    } else {
        nodes = 0;
    }

    if (maxTriIdx > 0 && rawTriIdx != 0) {
        triangleIndices = new unsigned short[maxTriIdx];
        for (unsigned long i = 0; i < maxTriIdx; ++i) {
            triangleIndices[i] = be16(&rawTriIdx[i]);
        }
    } else {
        triangleIndices = 0;
    }

    printf("vtx:%ld tri:%ld\n", vertexCount, triangleCount);
}

OctreeTriangleIterator::OctreeTriangleIterator(Octree *tree, OctreeDebugNode *node)
{
    triangles = tree->triangleTable();
    vertices = tree->vertexTable();
    unsigned short *leafIndex = tree->indexTable();
    leafIndex += node->triangleOffset;
    current = leafIndex;
    leafIndex += node->triangleCount;
    end = leafIndex;
}

bool OctreeTriangleIterator::next()
{
    if (current >= end) return false;
    OctreeTriangle *triangle = &triangles[*current++];
    a[0] = &vertices[triangle->vertex[0]];
    a[1] = &vertices[triangle->vertex[1]];
    a[2] = &vertices[triangle->vertex[2]];
    color = (unsigned short)triangle->color;
    return true;
}
