#include "world/bindings.h"
#include "world/loaders.h"
#include "world/original.h"
#include "world/music.h"
#include "world/sound_ears.h"
#include "world/sound_events.h"
#include "world/sound_files.h"
#include "world/sound_play.h"
#include "world/sound_props.h"
#include "world/sound_slot.h"
#include "world/sound_tasks.h"
#include "world/sound_heroes.h"
#include "world/sound_matrix.h"
#include "world/sound_program.h"
#include "world/sound_sets.h"
#include "sounds/banks.h"
#include "zge/runtime_types.h"

namespace xmn::world {
namespace {
using port::function;
using port::method;
template <class Set> uint32_t read_sounds(SoundReader<Set>* r, const zge::XmlDocument* xml, const char* prefix) {
    if constexpr (std::is_same_v<Set, MobileSoundSet>) return uint8_t(original::read_mobile_sounds(&r->set, xml, prefix)) ? 1 : 0;
    else return Set::read(&r->set, xml, prefix) ? 1 : 0;
}
template <class Set, addr Base, addr Type> void inherit_sounds(SoundReader<Set>* r, void* from) {
    Set* const other = static_cast<Set*>(zge::dynamic_cast_to(from, Base, Type));
    if (!other) return;
    if constexpr (std::is_same_v<Set, MobileSoundSet>) xmn::world::inherit_mobile_sounds(&r->set, other);
    else Set::inherit(&r->set, other);
}
template <class Set, addr Base, addr Type> void take_sounds(SoundReader<Set>* r, void* from) {
    if (Set* const other = static_cast<Set*>(zge::dynamic_cast_to(from, Base, Type))) Set::take(&r->set, other);
}
template <class Set> SoundReader<Set>* destroy_reader(SoundReader<Set>* r, uint32_t with_memory) {
    Set::destruct(&r->set);
    r->table = original::kNoMobileSoundsTable;
    if (with_memory & 1) zge::operator_delete(r);
    return r;
}
constexpr addr kSoundsType = 0x825b34, kMobileSoundsType = 0x825b98, kAISoundsType = 0x827634, kSlideSoundsType = 0x830578;
template <NamedSound::Kind K> uint8_t settle_as(NamedSound* s, uint32_t value, uint8_t stops_waiting) { return NamedSound::settle(s, value, K, stops_waiting); }
template <class Event> Event* destruct_event(Event* e, uint32_t with_memory) {
    Event::destruct(e);
    return destroy_event(e, with_memory);
}
void fire_switch(SoundSwitchEvent* e, addr scene) { port::virtual_call<void>(e, 3, scene); }
SlideSounds* destroy_slide_sounds(SlideSounds* s, uint32_t with_memory) {
    SlideSounds::destruct(s);
    if (with_memory & 1) zge::operator_delete(s);
    return s;
}
SoundSwitchEvent* destroy_switch(SoundSwitchEvent* e, uint32_t with_memory) {
    constexpr addr kPool = 0x8d85f4;                                       // of the plain switches
    SoundSwitchEvent::destruct(e);
    if (with_memory & 1) give(guest::ref<Pool>(kPool), e);
    return e;
}
template <addr Name> addr class_name() { return Name; }
// The tables of the parts of a sound event hold its destructor, moved back to the event's start.
template <auto Destroy, class Event, uint32_t Part> Event* destroy_from_part(uint8_t* part, uint32_t with_memory) {
    return Destroy(reinterpret_cast<Event*>(part - Part), with_memory);
}
Loader* destroy_sound_loader(Loader* l, uint32_t with_memory) {
    Loader::destruct(l);
    if (with_memory & 1) zge::operator_delete(l);
    return l;
}
constexpr port::Binding kProgram[] = {
    function<&create_sound_memory>(0x5ff060, "world::create_sound_memory"),
    function<&end_sound_memory>(0x5ff0b0, "world::end_sound_memory"),
    function<&allocate_sound>(0x5ff0c0, "world::allocate_sound"),
    function<&allocate_for_sounds>(0x5ff0e0, "world::allocate_for_sounds"),
    function<&release_sound>(0x5ff100, "world::release_sound"),
    function<&allocate_voice>(0x5ff110, "world::allocate_voice"),
    function<&release_voice>(0x5ff120, "world::release_voice"),
    port::registers<&find_buses, port::At::Eax, port::At::Stack, port::At::Stack, port::At::Ebx>(0x5ff130, "world::find_buses"),
    function<&set_level_of_buses>(0x5ff170, "world::set_level_of_buses"),
    port::registers<&fade_buses, port::At::None, port::At::Ebx, port::At::Edi>(0x5ff2e0, "world::fade_buses"),
    function<&finish_sounds_of_mode>(0x5ff330, "world::finish_sounds_of_mode"),
    function<&sound_runs>(0x5ff520, "world::sound_runs"),
    function<&end_sound_program>(0x5ff540, "world::end_sound_program"),
    function<&new_ears_of_pad>(0x5ff560, "world::new_ears_of_pad"),
    function<&ears_of_pad>(0x5ff5d0, "world::ears_of_pad"),
    function<&material_of_kind>(0x5ff5e0, "world::material_of_kind"),
    function<&set_auditions>(0x5ff5f0, "world::set_auditions"),
    function<&set_music_volume>(0x5ff600, "world::set_music_volume"),
    function<&set_voice_volume>(0x5ff630, "world::set_voice_volume"),
    function<&set_effect_volume>(0x5ff680, "world::set_effect_volume"),
    function<&fade_effects>(0x5ff6e0, "world::fade_effects"),
    function<&effects_fade>(0x5ff780, "world::effects_fade"),
    function<&game_sounds_fade>(0x5ff850, "world::game_sounds_fade"),
    function<&fade_speech>(0x5ff880, "world::fade_speech"),
    function<&fade_scene_speech>(0x5ff920, "world::fade_scene_speech"),
    function<&scene_speech_fades>(0x5ff9c0, "world::scene_speech_fades"),
    function<&end_fade_of_menu_sounds>(0x5ffa10, "world::end_fade_of_menu_sounds"),
    function<&play_accept>(0x5ffaa0, "world::play_accept"),
    function<&start_sounds>(0x5ffb00, "world::start_sounds"),
    function<&update_sounds>(0x5ffbe0, "world::update_sounds"),
    method<&BusScope::read>(0x5ffdb0, "world::BusScope::read"),
    function<&load_sounds_of_mode>(0x5ffea0, "world::load_sounds_of_mode"),
    function<&forget_sounds_of_mode>(0x600270, "world::forget_sounds_of_mode"),
    function<&start_sound_files>(0x600460, "world::start_sound_files"),
    function<&create_sound_loaders>(0x600470, "world::create_sound_loaders"),
    function<&delete_sound_loaders>(0x600520, "world::delete_sound_loaders"),
    function<&close_sound_files>(0x6005b0, "world::close_sound_files"),
    function<&show_subtitle_of_cue>(0x600640, "world::show_subtitle_of_cue"),
    function<&resume_voice>(0x600680, "world::resume_voice"),
    function<&stop_voice>(0x6006d0, "world::stop_voice"),
    function<&hash_of_file_name>(0x600770, "world::hash_of_file_name"),
    method<&SoundFile::open_bank>(0x6007b0, "world::SoundFile::open_bank"),
    function<&load_sound_file>(0x600900, "world::load_sound_file"),
    function<&start_cues>(0x600a60, "world::start_cues"),
    function<&show_loading_while_searched>(0x600450, "world::show_loading_while_searched"),
    function<&forget_play_times_of_files>(0x600580, "world::forget_play_times_of_files"),
    function<&xmn::sounds::forget_play_times>(0x47e0c0, "sounds::forget_play_times"),
    function<&fade_game_sounds>(0x5ff7b0, "world::fade_game_sounds"),
    function<&film_volume>(0x5ff6d0, "world::film_volume"),
    function<&play_back>(0x5ffac0, "world::play_back"),
    function<&level_of_buses>(0x5ffb70, "world::level_of_buses"),
    function<&resume_files>(0x600ae0, "world::resume_files"),
    function<&stop_files>(0x600b20, "world::stop_files"),
    function<&start_ears>(0x600bf0, "world::start_ears"),
    function<&end_ears>(0x600c30, "world::end_ears"),
    method<&destroy_sound_loader>(0x600750, "world::destroy_sound_loader"),
    method<&load_sounds<1, 0>>(0x600b90, "world::load_sounds"),
    method<&load_sounds<0, 0>>(0x600bb0, "world::load_streams"),
    method<&load_sounds<0, 1>>(0x600bd0, "world::load_spoken_streams"),
};
constexpr port::Binding kSounds[] = {
    method<&update_ears>(0x600c50, "world::update_ears"),
    function<&update_all_ears>(0x601050, "world::update_all_ears"),
    function<&nearest_ears>(0x6011e0, "world::nearest_ears"),
    function<&create_music>(0x602450, "world::create_music"),
    function<&Music::take>(0x6024b0, "world::Music::take"),
    function<&Music::find>(0x6024d0, "world::Music::find"),
    function<&music_plays>(0x602500, "world::music_plays"),
    function<&pause_music>(0x602530, "world::pause_music"),
    method<&Music::end>(0x602590, "world::Music::end"),
    method<&Music::play>(0x602610, "world::Music::play"),
    method<&Music::update>(0x602650, "world::Music::update"),
    function<&stop_music>(0x6028e0, "world::stop_music"),
    function<&update_music>(0x602940, "world::update_music"),
    function<&forget_music>(0x602a80, "world::forget_music"),
    method<&Source::construct>(0x602b50, "world::Source::construct"),
    function<&note_object>(0x602bc0, "world::note_object"),
    function<&allocate_prop_link>(0x602c00, "world::allocate_prop_link"),
    method<&Prop::construct>(0x602c20, "world::Prop::construct"),
    method<&Prop::start_at>(0x602ca0, "world::Prop::start_at"),
    function<&finish_props>(0x602d00, "world::finish_props"),
    function<&note_geometry>(0x602f20, "world::note_geometry"),
    method<&PropScope::read>(0x602f90, "world::PropScope::read"),
    function<&create_props>(0x603130, "world::create_props"),
    method<&Source::stop>(0x5ea520, "world::Source::stop"),
    method<&Source::start>(0x5eaef0, "world::Source::start"),
    method<&Music::list>(0x5eafa0, "world::Music::list"),
    function<&Source::find>(0x60b1c0, "world::Source::find"),
};
constexpr port::Binding kSlots[] = {
    method<&NamedSound::construct>(0x60a150, "world::NamedSound::construct"),
    function<&create_named_sounds>(0x60a160, "world::create_named_sounds"),
    function<&set_all_wait>(0x60a1b0, "world::set_all_wait"),
    method<&VoiceSlot::construct>(0x60a1c0, "world::VoiceSlot::construct"),
    method<&VoiceSlot::forget>(0x60a1e0, "world::VoiceSlot::forget"),
    method<&VoiceSlot::is_playing>(0x60a240, "world::VoiceSlot::is_playing"),
    method<&NamedSound::name>(0x60a260, "world::NamedSound::name"),
    function<&wait_for_files>(0x60a280, "world::wait_for_files"),
    method<&NamedSound::is_settled>(0x60a2c0, "world::NamedSound::is_settled"),
    function<&voice_ended>(0x60a2e0, "world::voice_ended"),
    method<&VoiceSlot::set_volume>(0x60a300, "world::VoiceSlot::set_volume"),
    method<&VoiceSlot::set_pitch>(0x60a360, "world::VoiceSlot::set_pitch"),
    method<&VoiceSlot::stop>(0x60a3c0, "world::VoiceSlot::stop"),
    method<&NamedSound::length_place>(0x60a5c0, "world::NamedSound::length_place"),
    method<&NamedSound::is_same>(0x60a640, "world::NamedSound::is_same"),
    method<&VoiceSlot::destruct>(0x60a6e0, "world::VoiceSlot::destruct"),
    method<&VoiceSlot::play>(0x60a6f0, "world::VoiceSlot::play"),
    method<&VoiceSlot::move>(0x60a8d0, "world::VoiceSlot::move"),
    method<&NamedSound::look_up>(0x60a9c0, "world::NamedSound::look_up"),
    method<&play_once>(0x60ab80, "world::play_once"),
    method<&NamedSound::set>(0x60abf0, "world::NamedSound::set"),
    method<&NamedSound::assign>(0x60ac20, "world::NamedSound::assign"),
    function<&look_up_again>(0x60ace0, "world::look_up_again"),
    function<&finish_named_sounds>(0x60adf0, "world::finish_named_sounds"),
    method<&NamedSound::destruct>(0x60ae30, "world::NamedSound::destruct"),
    method<&NamedSound::set_by_text>(0x60ae80, "world::NamedSound::set_by_text"),
    method<&AttachedSource::attach>(0x60aed0, "world::AttachedSource::attach"),
    method<&AttachedSource::owner_goes>(0x60af40, "world::AttachedSource::owner_goes"),
    method<&Source::change>(0x60b210, "world::Source::change"),
    function<&create_attached_sources>(0x60afc0, "world::create_attached_sources"),
    function<&forget_attached_sources>(0x60afd0, "world::forget_attached_sources"),
    function<&update_attached_sources>(0x60b040, "world::update_attached_sources"),
    method<&AttachedSource::construct>(0x60b0d0, "world::AttachedSource::construct"),
    method<&AttachedSource::destruct>(0x60b100, "world::AttachedSource::destruct"),
    method<&AttachedSource::destroy>(0x60b170, "world::AttachedSource::destroy"),
    function<&create_source_lists>(0x60b190, "world::create_source_lists"),
    function<&forget_sources>(0x60b2a0, "world::forget_sources"),
    function<&update_sources>(0x60b350, "world::update_sources"),
    method<&Speech::end>(0x60b440, "world::Speech::end"),
    function<&forget_speeches>(0x60b490, "world::forget_speeches"),
    function<&delete_speech>(0x60b4b0, "world::delete_speech"),
    function<&update_speeches>(0x60b4d0, "world::update_speeches"),
    function<&start_noting_variants>(0x60b550, "world::start_noting_variants"),
    function<&end_noting_variants>(0x60b560, "world::end_noting_variants"),
    method<&Speech::begin>(0x60b570, "world::Speech::begin"),
    function<&create_speeches>(0x60b650, "world::create_speeches"),
    function<&Speech::of>(0x60b690, "world::Speech::of"),
    function<&create_speech>(0x60b6f0, "world::create_speech"),
    method<&Speech::say>(0x60b710, "world::Speech::say"),
    function<&Speech::speak>(0x60b850, "world::Speech::speak"),
    method<&settle_as<NamedSound::Cue>>(0x60a440, "world::settle_as_cue"),
    method<&settle_as<NamedSound::Sample>>(0x60a4a0, "world::settle_as_sample"),
    method<&settle_as<NamedSound::Table>>(0x60a500, "world::settle_as_table"),
    method<&settle_as<NamedSound::Stream>>(0x60a560, "world::settle_as_stream"),
};
constexpr port::Binding kPlaying[] = {
    method<&LoopPlayer::move>(0x5be300, "world::LoopPlayer::move"),
    function<&create_ending_sounds>(0x606d60, "world::create_ending_sounds"),
    method<&PassingPlayer::move_start>(0x606d70, "world::PassingPlayer::move_start"),
    method<&LoopPlayer::play_loops>(0x606e40, "world::LoopPlayer::play_loops"),
    method<&play_collision>(0x606ec0, "world::play_collision"),
    method<&construct_cries>(0x606f90, "world::construct_cries"),
    method<&inherit_cries>(0x607010, "world::inherit_cries"),
    method<&play_cry>(0x607080, "world::play_cry"),
    method<&PassingPlayer::end>(0x607190, "world::PassingPlayer::end"),
    method<&PassingPlayer::note_start>(0x6072b0, "world::PassingPlayer::note_start"),
    method<&PassingPlayer::play_passing>(0x6072f0, "world::PassingPlayer::play_passing"),
    method<&PassingPlayer::stop_passing>(0x607340, "world::PassingPlayer::stop_passing"),
    function<&read_sound>(0x607710, "world::read_sound"),
    function<&read_sound_name>(0x607830, "world::read_sound_name"),
    function<&read_sound_flag>(0x607910, "world::read_sound_flag"),
    function<&read_sound_number>(0x6079a0, "world::read_sound_number"),
    method<&LoopPlayer::update>(0x607a20, "world::LoopPlayer::update"),
    method<&play_contact>(0x607b90, "world::play_contact"),
    method<&read_cries>(0x607c70, "world::read_cries"),
    method<&inherit_mobile_sounds>(0x608400, "world::inherit_mobile_sounds"),
    function<&read_sound_plainly>(0x608440, "world::read_sound_plainly"),
    method<&FadingPlayer::update>(0x608460, "world::FadingPlayer::update"),
    method<&PassingPlayer::begin>(0x609a80, "world::PassingPlayer::begin"),
    method<&PassingPlayer::fly>(0x609b70, "world::PassingPlayer::fly"),
    method<&read_projectile_sounds>(0x609e30, "world::read_projectile_sounds"),
    method<&read_mobile_sounds>(0x609fc0, "world::read_mobile_sounds"),
    function<&update_ending_sounds>(0x60a120, "world::update_ending_sounds"),
    port::registers<&prefixed, port::At::Eax, port::At::Esi, port::At::Ecx, port::At::Edx>(0x607690, "world::prefixed"),
};
constexpr port::Binding kSoundEvents[] = {
    method<&SoundSwitchEvent::set_target>(0x5ea580, "world::SoundSwitchEvent::set_target"),
    function<&create_event_sounds>(0x5ea630, "world::create_event_sounds"),
    function<&find_switch>(0x5ea660, "world::find_switch"),
    method<&SoundDefaultsEvent::fire>(0x5ea690, "world::SoundDefaultsEvent::fire"),
    method<&TriggerSoundEvent::accept>(0x5ea740, "world::TriggerSoundEvent::accept"),
    method<&StopStreamsEvent::fire>(0x5ea7a0, "world::StopStreamsEvent::fire"),
    method<&construct_projectile_sounds>(0x5ea7c0, "world::construct_projectile_sounds"),
    method<&destruct_projectile_sounds>(0x5ea860, "world::destruct_projectile_sounds"),
    method<&SoundSwitchEvent::construct>(0x5ea910, "world::SoundSwitchEvent::construct"),
    method<&SoundSwitchEvent::destruct>(0x5ea990, "world::SoundSwitchEvent::destruct"),
    method<&AnimObjSoundEvent::construct>(0x5ea9b0, "world::AnimObjSoundEvent::construct"),
    method<&AnimObjSoundEvent::destruct>(0x5eaa50, "world::AnimObjSoundEvent::destruct"),
    method<&CollidableSoundEvent::construct>(0x5eaab0, "world::CollidableSoundEvent::construct"),
    method<&DestructibleSoundEvent::construct>(0x5eab40, "world::DestructibleSoundEvent::construct"),
    method<&DestructibleSoundEvent::destruct>(0x5eabe0, "world::DestructibleSoundEvent::destruct"),
    method<&TurretSoundEvent::construct>(0x5eac40, "world::TurretSoundEvent::construct"),
    method<&ClothSoundEvent::construct>(0x5ead30, "world::ClothSoundEvent::construct"),
    method<&PropSoundEvent::construct>(0x5eadf0, "world::PropSoundEvent::construct"),
    method<&StopStreamsEvent::construct>(0x5eae90, "world::StopStreamsEvent::construct"),
    function<&give_sounds_of_figure>(0x5eb000, "world::give_sounds_of_figure"),
    function<&give_sounds_of_emitter>(0x5eb050, "world::give_sounds_of_emitter"),
    function<&give_sounds_of_light>(0x5eb0b0, "world::give_sounds_of_light"),
    function<&give_sounds_of_kind>(0x5eb0f0, "world::give_sounds_of_kind"),
    method<&PropSoundEvent::fire>(0x5eb180, "world::PropSoundEvent::fire"),
    method<&SoundDefaultsEvent::construct>(0x5eb1f0, "world::SoundDefaultsEvent::construct"),
    method<&MusicEvent::construct>(0x5eb2a0, "world::MusicEvent::construct"),
    method<&MusicEvent::fire>(0x5eb340, "world::MusicEvent::fire"),
    method<&SoundSwitchEvent::read_switch>(0x5eb440, "world::SoundSwitchEvent::read_switch"),
    method<&SoundSwitchEvent::fire>(0x5eb5e0, "world::SoundSwitchEvent::fire"),
    method<&AnimObjSoundEvent::give>(0x5eb660, "world::AnimObjSoundEvent::give"),
    method<&AnimObjSoundEvent::give_to_hero>(0x5eb7e0, "world::AnimObjSoundEvent::give_to_hero"),
    method<&AnimObjSoundEvent::accept>(0x5eb8a0, "world::AnimObjSoundEvent::accept"),
    function<&AnimObjSoundEvent::read>(0x5eb940, "world::AnimObjSoundEvent::read"),
    method<&CollidableSoundEvent::accept>(0x5eb9e0, "world::CollidableSoundEvent::accept"),
    function<&CollidableSoundEvent::read>(0x5eba60, "world::CollidableSoundEvent::read"),
    method<&DestructibleSoundEvent::give>(0x5ebaf0, "world::DestructibleSoundEvent::give"),
    method<&DestructibleSoundEvent::accept>(0x5ebb50, "world::DestructibleSoundEvent::accept"),
    function<&DestructibleSoundEvent::read>(0x5ebba0, "world::DestructibleSoundEvent::read"),
    method<&TurretSoundEvent::give>(0x5ebc40, "world::TurretSoundEvent::give"),
    method<&TurretSoundEvent::accept>(0x5ebcb0, "world::TurretSoundEvent::accept"),
    function<&TurretSoundEvent::read>(0x5ebd00, "world::TurretSoundEvent::read"),
    method<&ClothSoundEvent::give>(0x5ebed0, "world::ClothSoundEvent::give"),
    method<&ClothSoundEvent::accept>(0x5ebf30, "world::ClothSoundEvent::accept"),
    function<&ClothSoundEvent::read>(0x5ebf80, "world::ClothSoundEvent::read"),
    function<&PropSoundEvent::read>(0x5ec020, "world::PropSoundEvent::read"),
    function<&SoundDefaultsEvent::read>(0x5ec110, "world::SoundDefaultsEvent::read"),
    function<&TriggerSoundEvent::read>(0x5ec320, "world::TriggerSoundEvent::read"),
    method<&SpeakEvent::accept>(0x5ec3c0, "world::SpeakEvent::accept"),
    function<&SpeakEvent::read>(0x5ec440, "world::SpeakEvent::read"),
    function<&MusicEvent::read>(0x5ec590, "world::MusicEvent::read"),
    function<&StopStreamsEvent::read>(0x5ec760, "world::StopStreamsEvent::read"),
    method<&TurretSoundEvent::destruct>(0x5ec8e0, "world::TurretSoundEvent::destruct"),
    method<&ClothSoundEvent::destruct>(0x5ec9b0, "world::ClothSoundEvent::destruct"),
    method<&StealthEvent::fire>(0x5ecb30, "world::StealthEvent::fire"),
    method<&StealthEvent::construct>(0x5ecb50, "world::StealthEvent::construct"),
    function<&StealthEvent::read>(0x5ecbb0, "world::StealthEvent::read"),
    method<&destruct_event<AnimObjSoundEvent>>(0x5ec800, "world::AnimObjSoundEvent::destroy"),
    method<&destruct_event<CollidableSoundEvent>>(0x5ec830, "world::CollidableSoundEvent::destroy"),
    method<&destruct_event<DestructibleSoundEvent>>(0x5ec880, "world::DestructibleSoundEvent::destroy"),
    method<&destruct_event<TurretSoundEvent>>(0x5ec8b0, "world::TurretSoundEvent::destroy"),
    method<&destruct_event<ClothSoundEvent>>(0x5ec980, "world::ClothSoundEvent::destroy"),
    method<&destruct_event<PropSoundEvent>>(0x5eca00, "world::PropSoundEvent::destroy"),
    method<&destruct_event<TriggerSoundEvent>>(0x5eca60, "world::TriggerSoundEvent::destroy"),
    method<&destruct_event<SpeakEvent>>(0x5ecaa0, "world::SpeakEvent::destroy"),
    method<&destruct_event<MusicEvent>>(0x5ecad0, "world::MusicEvent::destroy"),
    method<&destroy_event<SoundDefaultsEvent>>(0x5eca40, "world::SoundDefaultsEvent::destroy"),
    method<&destroy_event<StopStreamsEvent>>(0x5ecb10, "world::StopStreamsEvent::destroy"),
    method<&destroy_event<StealthEvent>>(0x5ecc60, "world::StealthEvent::destroy"),
    method<&fire_switch>(0x5eaa30, "world::fire_switch"),
    method<&destroy_switch>(0x5ec7c0, "world::destroy_switch"),
    method<&destroy_from_part<&destruct_event<AnimObjSoundEvent>, AnimObjSoundEvent, 0x34>>(0x5eaa40, "world::destroy_from_part<AnimObjSoundEvent, 0x34>"),
    method<&destroy_from_part<&destruct_event<CollidableSoundEvent>, CollidableSoundEvent, 0x34>>(0x5eab20, "world::destroy_from_part<CollidableSoundEvent, 0x34>"),
    method<&destroy_from_part<&destruct_event<CollidableSoundEvent>, CollidableSoundEvent, 0x64>>(0x5eab30, "world::destroy_from_part<CollidableSoundEvent, 0x64>"),
    method<&destroy_from_part<&destruct_event<DestructibleSoundEvent>, DestructibleSoundEvent, 0x34>>(0x5eabb0, "world::destroy_from_part<DestructibleSoundEvent, 0x34>"),
    method<&destroy_from_part<&destruct_event<DestructibleSoundEvent>, DestructibleSoundEvent, 0x64>>(0x5eabc0, "world::destroy_from_part<DestructibleSoundEvent, 0x64>"),
    method<&destroy_from_part<&destruct_event<DestructibleSoundEvent>, DestructibleSoundEvent, 0x7c>>(0x5eabd0, "world::destroy_from_part<DestructibleSoundEvent, 0x7c>"),
    method<&destroy_from_part<&destruct_event<TurretSoundEvent>, TurretSoundEvent, 0x34>>(0x5eacd0, "world::destroy_from_part<TurretSoundEvent, 0x34>"),
    method<&destroy_from_part<&destruct_event<TurretSoundEvent>, TurretSoundEvent, 0x64>>(0x5eace0, "world::destroy_from_part<TurretSoundEvent, 0x64>"),
    method<&destroy_from_part<&destruct_event<TurretSoundEvent>, TurretSoundEvent, 0x7c>>(0x5eacf0, "world::destroy_from_part<TurretSoundEvent, 0x7c>"),
    method<&destroy_from_part<&destruct_event<ClothSoundEvent>, ClothSoundEvent, 0x34>>(0x5eadc0, "world::destroy_from_part<ClothSoundEvent, 0x34>"),
    method<&destroy_from_part<&destruct_event<ClothSoundEvent>, ClothSoundEvent, 0x64>>(0x5eadd0, "world::destroy_from_part<ClothSoundEvent, 0x64>"),
    method<&destroy_from_part<&destruct_event<ClothSoundEvent>, ClothSoundEvent, 0x78>>(0x5eade0, "world::destroy_from_part<ClothSoundEvent, 0x78>"),
    function<&class_name<0x7abae8>>(0x5eaa20, "world::class_name<0x7abae8>"),
    function<&class_name<0x7abad4>>(0x5eab10, "world::class_name<0x7abad4>"),
    function<&class_name<0x7ababc>>(0x5eaba0, "world::class_name<0x7ababc>"),
    function<&class_name<0x7abaac>>(0x5eacc0, "world::class_name<0x7abaac>"),
    function<&class_name<0x7aba80>>(0x5eadb0, "world::class_name<0x7aba80>"),
    function<&class_name<0x7aba48>>(0x5eae70, "world::class_name<0x7aba48>"),
    function<&class_name<0x7aba38>>(0x5eae80, "world::class_name<0x7aba38>"),
    function<&FireRaptorSpawnEvent::read>(0x5ebe10, "world::FireRaptorSpawnEvent::read"),
    method<&FireRaptorSpawnEvent::destroy>(0x5ec920, "world::FireRaptorSpawnEvent::destroy"),
    method<&FireRaptorSpawnEvent::accept>(0x5ebda0, "world::FireRaptorSpawnEvent::accept"),
    method<&destroy_from_part<&FireRaptorSpawnEvent::destroy, FireRaptorSpawnEvent, 0x14>>(0x5ead10, "world::destroy_from_part<FireRaptorSpawnEvent, 0x14>"),
    method<&destroy_from_part<&FireRaptorSpawnEvent::destroy, FireRaptorSpawnEvent, 0x48>>(0x5ead20, "world::destroy_from_part<FireRaptorSpawnEvent, 0x48>"),
};
constexpr port::Binding kMatrices[] = {
    function<&delete_matrix_loader>(0x601320, "world::delete_matrix_loader"),
    function<&find_sorted>(0x601340, "world::find_sorted"),
    function<&matrices_of_group>(0x601420, "world::matrices_of_group"),
    method<&SoundMatrix::find_element>(0x601480, "world::SoundMatrix::find_element"),
    function<&find_matrix>(0x6014c0, "world::find_matrix"),
    function<&read_matrix_sound>(0x601530, "world::read_matrix_sound"),
    function<&read_matrix_effect>(0x6015f0, "world::read_matrix_effect"),
    method<&MatrixElement::release>(0x601690, "world::MatrixElement::release"),
    method<&SoundWithEffect::construct>(0x601390, "world::SoundWithEffect::construct"),
    method<&SoundWithEffect::assign>(0x6013b0, "world::SoundWithEffect::assign"),
    method<&SoundWithEffect::assign_attack>(0x6013d0, "world::SoundWithEffect::assign_attack"),
    method<&SoundWithEffect::construct_attack>(0x601500, "world::SoundWithEffect::construct_attack"),
    method<&MatrixElement::set>(0x601700, "world::MatrixElement::set"),
    function<&create_matrices>(0x6018e0, "world::create_matrices"),
    function<&forget_matrices>(0x601970, "world::forget_matrices"),
    method<&MatrixElement::read>(0x6019f0, "world::MatrixElement::read"),
    function<&exchange_elements>(0x601c70, "world::exchange_elements"),
    function<&sort_elements>(0x601cc0, "world::sort_elements"),
    method<&MatrixScope::read>(0x601db0, "world::MatrixScope::read"),
};
constexpr port::Binding kHeroSounds[] = {
    method<&SlideSounds::gain>(0x606cc0, "world::SlideSounds::gain"),
    method<&SlideSounds::construct>(0x6070d0, "world::SlideSounds::construct"),
    method<&IcemanSounds::construct>(0x607e10, "world::IcemanSounds::construct"),
    method<&NightcrawlerSounds::read>(0x6086f0, "world::NightcrawlerSounds::read"),
    method<&NightcrawlerPlayer::update>(0x608930, "world::NightcrawlerPlayer::update"),
    method<&NightcrawlerPlayer::switch_teleport>(0x6089e0, "world::NightcrawlerPlayer::switch_teleport"),
    method<&NightcrawlerPlayer::switch_shadow>(0x608b40, "world::NightcrawlerPlayer::switch_shadow"),
    method<&SlideSounds::read>(0x608bd0, "world::SlideSounds::read"),
    method<&IcemanSounds::read>(0x608cd0, "world::IcemanSounds::read"),
    method<&IcemanPlayer::construct>(0x609370, "world::IcemanPlayer::construct"),
    method<&IcemanPlayer::update>(0x6095c0, "world::IcemanPlayer::update"),
    method<&read_slide_sounds>(0x60a100, "world::read_slide_sounds"),
    method<&SlideSounds::destruct>(0x5d05d0, "world::SlideSounds::destruct"),
    method<&destroy_slide_sounds>(0x607170, "world::destroy_slide_sounds"),
    method<&destroy_from_part<&destroy_slide_sounds, SlideSounds, 0x34>>(0x607160, "world::destroy_from_part<SlideSounds, 0x34>"),
    method<&destroy_reader<SlideSounds>>(0x607660, "world::destroy_reader<SlideSounds>"),
    method<&destroy_from_part<&destroy_reader<SlideSounds>, SoundReader<SlideSounds>, 0x38>>(0x607400, "world::destroy_from_part<SoundReader<SlideSounds>, 0x38>"),
    method<&destroy_from_part<&destroy_reader<SlideSounds>, SoundReader<SlideSounds>, 4>>(0x6073f0, "world::destroy_from_part<SoundReader<SlideSounds>, 4>"),
    method<&take_sounds<SlideSounds, kSoundsType, kSlideSoundsType>>(0x607410, "world::take_sounds<SlideSounds>"),
    method<&SlideSounds::take>(0x607440, "world::SlideSounds::take"),
    method<&inherit_sounds<SlideSounds, kSoundsType, kSlideSoundsType>>(0x607550, "world::inherit_sounds<SlideSounds>"),
    method<&SlideSounds::inherit>(0x607580, "world::SlideSounds::inherit"),
};
constexpr port::Binding kTasks[] = {
    method<&TaskVoices::is_empty>(0x6031c0, "world::TaskVoices::is_empty"),
    function<&forget_task_names>(0x6031f0, "world::forget_task_names"),
    function<&find_task_name>(0x603210, "world::find_task_name"),
    method<&TaskVoice::read>(0x603260, "world::TaskVoice::read"),
    method<&TaskVoice::take>(0x6032f0, "world::TaskVoice::take"),
    method<&TaskVoice::inherit>(0x603350, "world::TaskVoice::inherit"),
    method<&TaskSpeaker::play>(0x6033d0, "world::TaskSpeaker::play"),
    method<&TaskSpeaker::switch_to>(0x603420, "world::TaskSpeaker::switch_to"),
    method<&TaskSpeaker::update>(0x603570, "world::TaskSpeaker::update"),
    method<&TaskSpeaker::say_sighted>(0x603620, "world::TaskSpeaker::say_sighted"),
    method<&TaskSpeaker::say_lost>(0x603670, "world::TaskSpeaker::say_lost"),
    method<&TaskVoices::construct>(0x6036c0, "world::TaskVoices::construct"),
    method<&TaskVoices::destruct>(0x603730, "world::TaskVoices::destruct"),
    method<&TaskVoices::find>(0x603790, "world::TaskVoices::find"),
    function<&sort_task_names>(0x603810, "world::sort_task_names"),
    method<&TaskScope::create>(0x6038d0, "world::TaskScope::create"),
    method<&TaskVoice::destroy>(0x603920, "world::TaskVoice::destroy"),
    method<&TaskVoice::destruct>(0x603940, "world::TaskVoice::destruct"),
    method<&TaskScope::element>(0x603980, "world::TaskScope::element"),
    method<&TaskVoices::destroy>(0x603a90, "world::TaskVoices::destroy"),
    function<&create_task_names>(0x603ab0, "world::create_task_names"),
    method<&TaskVoices::read>(0x603b30, "world::TaskVoices::read"),
    method<&TaskVoices::take>(0x604b30, "world::TaskVoices::take"),
    method<&TaskVoices::inherit>(0x605bc0, "world::TaskVoices::inherit"),
};
constexpr port::Binding kSets[] = {
    method<&FadingSoundSet::construct>(0x4fed90, "world::FadingSoundSet::construct"),
    method<&SoundSet::destruct>(0x4fee20, "world::SoundSet::destruct"),
    method<&MobileSoundSet::construct>(0x4fee60, "world::MobileSoundSet::construct"),
    method<&MobileSoundSet::destruct>(0x4fef40, "world::MobileSoundSet::destruct"),
    method<&read_sounds<MobileSoundSet>>(0x4ff000, "world::read_sounds<MobileSoundSet>"),
    method<&inherit_sounds<MobileSoundSet, kSoundsType, kMobileSoundsType>>(0x4ff050, "world::inherit_sounds<MobileSoundSet>"),
    method<&SoundScope::construct>(0x4ff280, "world::SoundScope::construct"),
    method<&SoundScope::element>(0x4ff2e0, "world::SoundScope::element"),
    method<&construct_projectile_reader>(0x50e7c0, "world::construct_projectile_reader"),
    method<&read_sounds<PlacedSoundSet>>(0x50e820, "world::read_sounds<PlacedSoundSet>"),
    method<&PlacedSoundSet::read>(0x50e840, "world::PlacedSoundSet::read"),
    method<&FadingSoundSet::read>(0x50e970, "world::FadingSoundSet::read"),
    method<&SoundSet::read>(0x50e9f0, "world::SoundSet::read"),
    method<&WeaponSoundSet::construct>(0x50ea70, "world::WeaponSoundSet::construct"),
    method<&WeaponSoundSet::destruct>(0x50ead0, "world::WeaponSoundSet::destruct"),
    method<&read_sounds<WeaponSoundSet>>(0x50eb10, "world::read_sounds<WeaponSoundSet>"),
    method<&WeaponSoundSet::read>(0x50eb30, "world::WeaponSoundSet::read"),
    method<&AISoundSet::construct>(0x50eb80, "world::AISoundSet::construct"),
    method<&AISoundSet::destruct>(0x50ec10, "world::AISoundSet::destruct"),
    method<&read_sounds<AISoundSet>>(0x50eca0, "world::read_sounds<AISoundSet>"),
    method<&AISoundSet::read>(0x50ecc0, "world::AISoundSet::read"),
    method<&CollisionSounds::read>(0x50ed10, "world::CollisionSounds::read"),
    method<&SoundSet::take>(0x50f200, "world::SoundSet::take"),
    method<&SoundSet::has_starts>(0x50f280, "world::SoundSet::has_starts"),
    method<&SoundSet::has_ends>(0x50f2b0, "world::SoundSet::has_ends"),
    method<&SoundSet::has_ends_too>(0x50f2e0, "world::SoundSet::has_ends_too"),
    method<&PlacedSoundSet::inherit>(0x50f340, "world::PlacedSoundSet::inherit"),
    method<&SoundSet::inherit>(0x50f3c0, "world::SoundSet::inherit"),
    method<&destroy_reader<PlacedSoundSet>>(0x50f530, "world::destroy_reader<PlacedSoundSet>"),
    method<&WeaponSoundSet::inherit>(0x50f630, "world::WeaponSoundSet::inherit"),
    method<&destroy_reader<WeaponSoundSet>>(0x50f6a0, "world::destroy_reader<WeaponSoundSet>"),
    method<&inherit_sounds<AISoundSet, kSoundsType, kAISoundsType>>(0x50f7c0, "world::inherit_sounds<AISoundSet>"),
    method<&AISoundSet::inherit>(0x50f7f0, "world::AISoundSet::inherit"),
    method<&CollisionSounds::inherit>(0x50f840, "world::CollisionSounds::inherit"),
    method<&destroy_reader<AISoundSet>>(0x50f8b0, "world::destroy_reader<AISoundSet>"),
    method<&read_enabled_bone>(0x50f8e0, "world::read_enabled_bone"),
};
}
std::vector<std::span<const port::Binding>> sound_bindings() { return {kProgram, kSounds, kSlots, kPlaying, kSoundEvents, kMatrices, kHeroSounds, kTasks, kSets}; }
} // namespace xmn::world
