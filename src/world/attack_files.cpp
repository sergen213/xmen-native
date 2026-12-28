#include "world/sound_slot.h"
#include "world/attack_files.h"
#include "world/behavior_tree.h"
#include "world/health_pools.h"
#include "world/original.h"
#include "world/xml.h"
#include <cstring>

namespace xmn::world {
using zge::name_hash;
namespace {
namespace old = original;
using Text = Ptr<const char>;
void release(Text text) { if (text) old::release_text(text.get()); }
// The attributes of one element. What it does not name stays as it is.
class Element {
    const zge::XmlDocument* xml_;
    float* last_;
public:
    Element(const zge::XmlDocument* xml, float* last) : xml_(xml), last_(last) {}
    template <class F> void with(const char* name, F f) const {
        zge::TemporaryString text;
        xml_->attribute(&*text, name);
        if (text->length >= 1) f(text->text.get());
    }
    template <class T> void name(const char* name, T& to) const { with(name, [&](const char* t) { to = name_hash(0, t); }); }
    template <class T> void number(const char* name, T& to) const {
        static_assert(sizeof(T) == 4);
        with(name, [&](const char* t) {
            zge::original::c_sscanf(t, guest::ptr<const char>(zge::original::kFloatFormat), last_);
            to = std::bit_cast<T>(*last_);
        });
    }
    void count(const char* name, uint32_t& to) const { with(name, [&](const char* t) { to = whole(t); }); }
    void flag(const char* name, uint32_t& to) const { with(name, [&](const char* t) { to = whole(t) != 0; }); }
    void text(const char* name, Text& to, const char* label) const { with(name, [&](const char* t) { set_text(to, t, label); }); }
    void sound(const char* name, void* to) const {
        zge::TemporaryString text;
        xml_->attribute(&*text, name);
        xmn::world::NamedSound::set_by_text(static_cast<world::NamedSound*>(to), text->text.get(), 0, 1);
    }
    void choice(const char* name, uint32_t& to, std::initializer_list<std::pair<const char*, uint32_t>> all) const {
        with(name, [&](const char* t) {
            for (const auto& [word, value] : all) if (std::strcmp(t, word) == 0) { to = value; return; }
        });
    }
private:
    static uint32_t whole(const char* text) {
        port::Temporary<int32_t> number;
        zge::original::c_sscanf(text, guest::ptr<const char>(zge::original::kIntegerFormat), &*number);
        return uint32_t(*number);
    }
};
template <class F> void for_children(zge::XmlDocument* xml, const char* name, F f) {
    if (!xml->into()) return;
    do if (xml->hashed_name() == name_hash(0, name)) f();
    while (xml->next(nullptr));
}
template <class T> T* new_object() { return guest::ptr<T>(old::allocate(sizeof(T))); }
template <class Files, class Users> void end_files(Files& files, Users& users) {
    if (--users) return;
    for (auto& file : files) {
        if (!file.is_loaded) continue;
        for (auto& item : file.list)
            if (item) {
                port::virtual_call<void>(item.get(), 0, 1);
                item = {};
                file.is_loaded = 0;
            }
    }
    files[0] = {};
}
template <class Files, class Load> int32_t file_named(Files& files, const char* path, Load load) { // -1: no room
    const uint32_t name = name_hash(0, path);
    int32_t free = -1;
    for (int32_t i = 0; i < int32_t(files.size()); ++i) {
        if (!files[i].is_loaded) {
            if (free == -1) free = i;
        } else if (files[i].name == name) return i;
    }
    if (free != -1) load(path, free);
    return free;
}
}
void set_text(Ptr<const char>& to, const char* text, const char* label) {
    release(to);
    char* const copy = old::allocate_text(uint32_t(std::strlen(text)) + 1, 0x1506, label);
    to = {guest::to_guest(copy)};
    std::strcpy(copy, text);
}

// ---- attacks
AttackInfo* construct_attack(AttackInfo* a) {
    std::memset(static_cast<void*>(a), 0, offsetof(AttackInfo, hit_effect_2));
    a->table = old::kAttackTable;
    a->damage_type = 2;
    a->most_hits = 1;
    a->turns_first = 1;
    a->blend = 0.1f;
    for (addr s = guest::to_guest(&a->hit_effect_2); s < guest::to_guest(a + 1); s += sizeof(SoundRef)) xmn::world::NamedSound::construct(guest::ptr<world::NamedSound>(s), 0);
    return a;
}
void destruct_attack(AttackInfo* a) {
    a->table = old::kAttackTable;
    release({a->impact_animation});
    release({a->death_animation});
    for (addr s = guest::to_guest(a + 1); s > guest::to_guest(&a->hit_effect_2);) xmn::world::NamedSound::destruct(guest::ptr<world::NamedSound>(s -= sizeof(SoundRef)));
}
AttackInfo* destroy_attack(AttackInfo* a, uint32_t with_memory) {
    destruct_attack(a);
    if (with_memory & 1) zge::operator_delete(a);
    return a;
}
Attacks* construct_attacks(Attacks* a) {
    *a = {old::kAttacksTable, {}};
    ++old::attack_file_users();
    return a;
}
void destruct_attacks(Attacks* a) {
    a->table = old::kAttacksTable;
    end_files(old::attack_files(), old::attack_file_users());
}
int load_attacks(const char* path, int32_t file) {
    auto& to = old::attack_files()[file];
    if (!old::attack_files_are_clear()) {
        old::attack_files()[0] = {};                       // the others are clear as well: this happens before anything is read
        old::attack_files_are_clear() = 1;
    }
    const Document xml;
    xml->load(path);
    xml->next("AIAttacks");
    port::Temporary<float> last;                           // number that was read last, also by the attack before
    uint32_t count = 0;
    for_children(xml, "Attack", [&] {
        const Element e(xml, &*last);
        AttackInfo* const a = construct_attack(new_object<AttackInfo>());
        to.list[count] = to_ptr(a);
        {
            zge::TemporaryString name, animation;
            xml->attribute(&*name, "Name");
            a->name = name_hash(0, name->text.get());
            xml->attribute(&*animation, "Animation");
            a->move = name_hash(0, animation->text.get());
            a->animation_data = old::animation_of_name(animation->text.get());
        }
        e.name("Weapon", a->weapon);
        a->damage = *last;                                 // that of the attack before, if it has none itself
        e.number("Damage", a->damage);
        e.number("SevereDamage", a->severe_damage);
        e.count("NumTargets", a->most_hits);
        e.with("DamageType", [a](const char* t) { a->damage_type = uint32_t(damage_type_named(t)); });
        e.number("PushDistance", a->push);
        e.flag("Knockdown", a->tells_victim);
        e.flag("Counterable", a->counterable);
        e.number("RecoveryTime", a->recovery_time);
        e.flag("Throwback", a->asks_victim);
        e.with("Range", [a](const char* t) {
            port::Temporary<float> range;
            zge::original::c_sscanf(t, guest::ptr<const char>(zge::original::kFloatFormat), &*range);
            a->radius = *range;
        });
        e.name("MagicAttackType", a->power);
        e.flag("BreakBlock", a->breaks_blocks);
        e.name("MagicAttackDirectorName", a->director);
        e.name("PreMagicAttackDirectorName", a->first_director);
        e.name("PostMagicAttackDirectorName", a->last_director);
        e.number("EndBlendTime", a->end_blend);
        e.flag("FaceTargetFirst", a->turns_first);
        e.text("ImpactAnimName", reinterpret_cast<Text&>(a->impact_animation), text::kAttackImpactLabel);
        e.with("DeathAnimName", [a](const char* t) { old::name_death_animation(a, t); });
        e.flag("TrackTarget", a->turns_always);
        e.name("AnimationLayer", a->exchange);
        e.flag("CheckWithGroup", a->checks_group);
        e.flag("ThrowTarget", a->starts_loud);
        e.name("AltAttackName", a->hit_name);
        e.number("ForwardVelocity", a->forward_speed);
        e.number("UpVelocity", a->up_speed);
        e.name("MoveDir", a->direction);
        e.name("AttackGetBlockReaction", a->blocked_value);
        e.with("AttackAnimationBlend", [a](const char* t) {
            port::Temporary<float> blend;
            zge::original::c_sscanf(t, guest::ptr<const char>(zge::original::kFloatFormat), &*blend);
            a->blend = *blend;
        });
        const char* const sounds[] = {"HitSoundMatrix", "BlockSoundMatrix", "AttackSound", "MissSound", "GrabSound", "GrabbedSound", "ThrowSound"};
        addr at = guest::to_guest(&a->hit_effect_2);
        for (const char* const name : sounds) e.sound(name, guest::ptr(at)), at += sizeof(SoundRef);
        ++count;
    });
    to.name = name_hash(0, path);
    to.is_loaded = 1;
    return 1;
}
Ptr<AttackInfo>* attacks_of_file(const char* path) {
    const int32_t file = file_named(old::attack_files(), path, load_attacks);
    return file == -1 ? nullptr : old::attack_files()[file].list;
}
int read_attacks(Attacks* a, const char* path) {
    a->list = to_ptr(attacks_of_file(path));
    return a->list ? 1 : 0;
}
void choose_hit_sound(SoundRef* s) {
    constexpr uint32_t kDefault = name_hash(0, "Default"), kGlobal = name_hash(0, "global");
    const addr slot = guest::to_guest(s);
    const addr sound = old::sound_of_slot(slot);
    if (!sound) return;
    old::resolve_sound(slot, old::sound_for_material(sound, old::armor_material()), 1);
    if (!s->get()) old::resolve_sound(slot, old::sound_for_material(kDefault, old::armor_material()), 1);
    if (!s->get()) old::resolve_sound(slot, old::sound_for_material(sound, kGlobal), 1);
}
void share_attacks(Attacks* a) {
    if (!a->list) return;
    for (uint32_t i = 0; AttackInfo* const attack = a->list.get()[i].get(); ++i) {
        choose_hit_sound(&attack->hit_effect_2);
        choose_hit_sound(&attack->hit_effect);
    }
}

// ---- reactions
Reaction* construct_reaction(Reaction* r) {
    std::memset(static_cast<void*>(r), 0, offsetof(Reaction, may_go_on));
    r->table = old::kReactionTable;
    r->gravity = 1;
    r->effect_does_not_stay = 1;
    r->defence = 1;
    r->defence_distance = 5;
    r->mask = 0x40;
    r->serious_damage_percent = std::bit_cast<uint32_t>(100.0f);
    return r;
}
void destruct_reaction(Reaction* r) {
    r->table = old::kReactionTable;
    for (const Text text : {r->animation, r->death_animation, r->block_animation, Text{r->block_side_animations[0]}, Text{r->block_side_animations[1]}, r->message}) release(text);
}
Reaction* destroy_reaction(Reaction* r, uint32_t with_memory) {
    destruct_reaction(r);
    if (with_memory & 1) zge::operator_delete(r);
    return r;
}
ReactionSet* construct_reaction_set(ReactionSet* s) {
    s->table = old::kReactionSetTable;
    s->name = 0;
    s->damage_factor = std::bit_cast<uint32_t>(1.0f);         // factor of the damage
    s->random = 0;
    s->count = 0;
    for (auto& r : s->list) r = {};
    return s;
}
ReactionSet* destroy_reaction_set(ReactionSet* s, uint32_t with_memory) {
    s->table = old::kReactionSetTable;
    for (auto& r : s->list) if (r) port::virtual_call<void>(r.get(), 0, 1), r = {};
    if (with_memory & 1) zge::operator_delete(s);
    return s;
}
int put_reaction(ReactionSet* s, int32_t at, Reaction* r) {
    if (at < 0 || at >= int32_t(std::size(s->list)) || s->list[at]) return 0;
    s->list[at] = to_ptr(r);
    ++s->count;
    return 1;
}
Reactions* construct_reactions(Reactions* r) {
    if (!old::reaction_files_are_clear()) {
        old::reaction_files()[0] = {};
        old::reaction_files_are_clear() = 1;
    }
    ++old::reaction_file_users();
    *r = {old::kReactionsTable, {}};
    return r;
}
void destruct_reactions(Reactions* r) {
    r->table = old::kReactionsTable;
    end_files(old::reaction_files(), old::reaction_file_users());
}
int load_reactions(Reactions*, const char* path, int32_t file) {
    auto& to = old::reaction_files()[file];
    const Document xml;
    xml->load(path);
    xml->next("AIAttackReactions");
    port::Temporary<float> last;
    uint32_t count = 0;
    for_children(xml, "AttackReaction", [&] {
        ReactionSet* const set = construct_reaction_set(new_object<ReactionSet>());
        to.list[count] = to_ptr(set);
        {
            const Element e(xml, &*last);
            zge::TemporaryString name;
            xml->attribute(&*name, "Name");
            set->name = name_hash(0, name->text.get());
            e.number("DamageMultiplier", set->damage_factor);
            e.flag("ChooseRandom", set->random);
        }
        int32_t at = 0;
        for_children(xml, "AttackReactionItem", [&] {
            const Element e(xml, &*last);
            Reaction* const r = construct_reaction(new_object<Reaction>());
            e.name("Name", r->order);
            e.text("ImpactAnimName", r->animation, text::kImpactLabel);
            e.text("DeathAnimName", r->death_animation, text::kDeathLabel);
            e.flag("LoopImpactAnimation", r->loops);
            e.choice("WaitType", r->time_kind, {{"None", Reaction::NoTime}, {"Time", Reaction::FixedTime}, {"AnimationLength", Reaction::WholeAnimation}, {"Infinite", Reaction::Forever}});
            e.number("WaitTime", r->time);
            e.flag("UseGravity", r->gravity);
            e.number("ImpactAnimBlend", r->blend);
            e.flag("DirectorAutoDelete", r->effect_does_not_stay);
            e.flag("Stunned", r->shocked);
            e.choice("BlockType", r->defence, {{"Block", 1}, {"Evade", 2}, {"Counter", 3}, {"Ignore", 4}, {"None", 0}});
            e.number("BlockTime", r->defence_time);
            e.number("BlockDist", r->defence_distance);
            e.number("BlockVal", r->defence_chance);
            e.text("BlockAnimName", r->block_animation, text::kBlockLabel);
            e.text("BlockLeftAnimName", reinterpret_cast<Text&>(r->block_side_animations[0]), text::kBlockLeftLabel);
            e.text("BlockRightAnimName", reinterpret_cast<Text&>(r->block_side_animations[1]), text::kBlockRightLabel);
            r->blocks_again = r->may_go_on = r->overrides_block_lock = 0;
            e.flag("InterruptAttack", r->blocks_again);
            e.flag("BlockLock", r->may_go_on);
            e.flag("BlockLockOverride", r->overrides_block_lock);
            e.number("PercentSeriousDamage", r->serious_damage_percent);
            e.with("BlockBehaviorKey", [r](const char* t) { old::name_block_key(r, t); });
            e.with("BlockMaskKey", [r](const char* t) { r->mask = mask_of_key(name_hash(0, t)); });
            put_reaction(set, at, r);
            ++at;
        });
        xml->out_of();
        ++count;
    });
    to.name = name_hash(0, path);
    to.is_loaded = 1;
    return 1;
}
int read_reactions(Reactions* r, const char* path) {
    const int32_t file = file_named(old::reaction_files(), path, [r](const char* p, int32_t f) { load_reactions(r, p, f); });
    if (file == -1) return 0;
    std::memcpy(static_cast<void*>(r->list), old::reaction_files()[file].list, sizeof r->list);
    return 1;
}

} // namespace xmn::world
