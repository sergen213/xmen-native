#pragma once
// Poses go from the model to the bodies of its ragdoll and back. Both have a skeleton; pairs of bones with the same name connect them.
#include "zge/physics_original.h"

namespace xmn::zge {
struct Bone { Ptr<const char> name; uint8_t keeps_place, unknown_05[3]; }; // keeps_place: its place in the parent never changes, only its turn
struct Skeleton {
    Ptr<int16_t> parents;                          // -1: none. A parent comes before its children
    int32_t parent_count;
    Ptr<Ptr<Bone>> bones;
    int32_t count;
    Ptr<BonePlace> rest;                           // within the parents
    int32_t rest_count;
    int32_t parent(int32_t i) const { return parents.get()[i]; }
};
struct BonePair {
    int16_t from, to;
    uint32_t unknown_04[3];
    BonePlace place;                               // of the second as the first sees it, in the pose at rest
};
static_assert(sizeof(BonePair) == 0x40);
struct ChainPair {                                 // two rows of bones with the same ends, but other bones between
    int16_t from_start, from_end, to_start, to_end;
    uint32_t unknown_08[2];
    BonePlace start, end;
    void set(const ChainPair*);
};
static_assert(sizeof(ChainPair) == 0x70);
struct SkeletonPairs {
    Ptr<Skeleton> from, to;
    PhysicsArray<BonePair> single;
    PhysicsArray<ChainPair> chains;
    PhysicsArray<int16_t> unpaired;                       // of `to`
    bool keep_unpaired;                            // they keep their place in the parent
    uint8_t unknown_2d[3];
    SkeletonPairs* set(const SkeletonPairs*);
    void free();
};
static_assert(sizeof(SkeletonPairs) == 0x30);
struct NamePair { Ptr<const char> from, to; };
struct PairSearch {
    Ptr<Skeleton> from, to;
    addr same_name;                                // compares two names; 0: large and small letters are the same
    PhysicsArray<NamePair> chains, only_there, only_back; // given by hand. The game gives none
    bool find_single, find_chains;
    uint8_t unknown_32[2];
    void free();                                         // the three lists
};
static_assert(sizeof(PairSearch) == 0x34);
struct Mapper {
    uint32_t table;
    uint16_t bytes, users;
    SkeletonPairs pairs;
    Mapper* construct(const SkeletonPairs*);
    Mapper* destroy(uint32_t free_it);
};
static_assert(sizeof(Mapper) == 0x38);

void find_pairs(const PairSearch*, SkeletonPairs* there, SkeletonPairs* back);
const BonePair* find_pair(int16_t from, const SkeletonPairs*);
int16_t find_bone(const Skeleton*, const char* name, addr same_name); // -1: none
void find_chain(bool* result, const Skeleton*, int16_t first, int16_t last, PhysicsArray<int16_t>* to); // the bones from `first` down to `last`
void map_pose(const Mapper*, const BonePlace* from, const BonePlace* within_parents, BonePlace* to);
void keep_places(const Skeleton*, BonePlace*);
void fix_places(Skeleton*, bool not_the_first);    // bones keep their place in the parent from now on
void leave_parents(int32_t count, const int16_t* parents, const BonePlace* root, const BonePlace* within, BonePlace* to);
void leave_parents_at_origin(int32_t count, const int16_t* parents, const BonePlace* within, BonePlace* to);
void enter_parents(int32_t count, const int16_t* parents, const BonePlace* root, const BonePlace* from, BonePlace* within);
void enter_parents_at_origin(int32_t count, const int16_t* parents, const BonePlace* from, BonePlace* within);
void enter_all(int32_t count, const BonePlace* into, const BonePlace* from, BonePlace* to);
} // namespace xmn::zge
