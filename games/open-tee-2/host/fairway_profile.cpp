// Everything PortableKit has to be told about Hot Shots Golf: Open Tee 2
// (USA, UCUS-98693). The framework reads the rest out of the game's own
// executable.
//
// The numbers here were read off the player's disc, not recalled: the disc id
// and title from PSP_GAME/PARAM.SFO, the hashes from the files themselves, the
// tag from offset 0xD0 of EBOOT.BIN, and the load image and overlay slots from
// the ELF's program headers.

#include "profile.hpp"

#include "psprecomp/elf32.hpp"

#include <array>
#include <cstddef>
#include <cstdint>

namespace portablekit {
namespace {

// The executable names this folder itself ("UCUS98693"). Whether it keeps
// other folders on the memory stick has not been seen yet.
constexpr SaveFolder kSaveFolders[] = {
    {"UCUS98693", "Game data", true},
};

// The published 0x90-byte table for tag 0xC0CB167C, as little-endian words,
// as Purun (MIT) carries it. This tag selects the older "~PSP" header layout,
// which has no 16-byte key. The disc also carries the plain executable as
// PSP_GAME/SYSDIR/BOOT.BIN (and USRDIR/hsgp_rel_umd.elf, byte for byte the
// same), so the decrypted result is checked against executable_sha256.
constexpr std::array<std::uint32_t, 36> kKeyTableWords = {
    0xDA8E36FAu, 0x5DD97447u, 0x76C19874u, 0x97E57EAFu, 0x1CAB09BDu, 0x9835BAC6u,
    0x03D39281u, 0x03B205CFu, 0x2882E734u, 0xE714F663u, 0xB96E2775u, 0xBD8AAFC7u,
    0x1DD3EC29u, 0xECA4A16Cu, 0x5F69EC87u, 0x85981E92u, 0x7CFCAE21u, 0xBAE9DD16u,
    0xE6A97804u, 0x2EEE02FCu, 0x61DF8A3Du, 0xDD310564u, 0x9697E149u, 0xC2453F3Bu,
    0xF91D8456u, 0x39DA6BC8u, 0xB3E5FEF5u, 0x89C593A3u, 0xFB5C8ABCu, 0x6C0B7212u,
    0xE10DD3CBu, 0x98D0B2A8u, 0x5FD61847u, 0xF0DC2357u, 0x7701166Au, 0x0F5C3B68u,
};

constexpr std::array<std::uint8_t, 0x90> key_table_bytes() {
    std::array<std::uint8_t, 0x90> bytes{};
    for (std::size_t i = 0; i < kKeyTableWords.size(); ++i)
        for (std::size_t b = 0; b < 4; ++b)
            bytes[i * 4 + b] = static_cast<std::uint8_t>(kKeyTableWords[i] >> (8 * b));
    return bytes;
}

constexpr std::array<std::uint8_t, 0x90> kKeyTable = key_table_bytes();

// The executable is ET_EXEC with one PT_LOAD at 0x08804000, filesz 0x337820,
// memsz 0x5BC400, so its image ends at 0x08DC0400. Thirteen more program
// headers place the game's MWo3 overlays (PSP_GAME/USRDIR/*.ovl) in two slots
// inside the BSS:
//   0x08D96B80  Title, First, MainMenu, CrsSel, TCharSelect_R, TOption,
//               TVTR, TResult, LoadMes, LastCheck, DressUp
//   0x08DAE300  NetAdhoc, NetInfra
// Each slot ends where the next begins; the last entry is the image's end.
// Checked against the overlay headers: the largest in the first slot
// (TResult) ends at 0x08DA9768, the largest in the second at 0x08DC0348.
constexpr std::uint32_t kOverlaySlots[] = {0x08D96B80u, 0x08DAE300u, 0x08DC0400u};

} // namespace

const GameProfile &game() {
    static const GameProfile profile{
        .app_name = "FairwayNative",
        .project_name = "Fairway",
        .env_prefix = "FAIRWAY",
        .data_organization = "Fairway",
        .data_application = "UCUS98693",

        .disc_id = "UCUS98693",
        .disc_id_display = "UCUS-98693",
        .game_title = "Hot Shots Golf: Open Tee 2",
        .executable_path_on_disc = "PSP_GAME/SYSDIR/EBOOT.BIN",
        .param_sfo_path_on_disc = "PSP_GAME/PARAM.SFO",
        .release_name = "the North American release",
        // PSP_GAME/SYSDIR/EBOOT.BIN of the North American release (1.00), and
        // the executable it decrypts to (PSP_GAME/SYSDIR/BOOT.BIN).
        .encrypted_executable_sha256 = "03040a4b77f6bea046deeed804ed39352620f1b887a6181bd6287cd8b6b29f56",
        .executable_sha256 = "4c17a0cd1f459bf6cc325fe83ec6a96ebc427b7e40645d8c4515f02784bc20c2",
        .decryption_tag = 0xC0CB167Cu,
        .decryption_key = {},
        .decryption_key_table = kKeyTable,

        // A fixed-address executable at the usual user base; its image fits
        // the 32 MiB of a PSP-1000 (PSP_SYSTEM_VER 3.96).
        .load_base = psprecomp::kDefaultPspUserLoadBase,
        .guest_ram_bytes = 32u * 1024u * 1024u,
        .boot_path = "disc0:/PSP_GAME/SYSDIR/EBOOT.BIN",
        .overlay_slots = kOverlaySlots,

        .save_game_name = "UCUS98693",
        .save_folders = kSaveFolders,

        // A guess: the disc id. Nothing about this game's ad hoc play is
        // known yet.
        .adhoc_product_code = "UCUS98693",

        // Not measured yet: the framework's default of 30 frames a second
        // until the game's pacing has been traced (FAIRWAY_TRACE_PACING).
        .frame_vblanks = 2,
        // The main thread unpacks menus and courses for 100-600 ms at a
        // stretch without a system call. At the default 20,000 blocks the
        // audio thread got a turn only every ~18 ms of that and the sound
        // broke up; 5,000 brought the gaps in a 60 s menu run from 19 to 8
        // at full speed.
        .starvation_interval = 5'000u,
        // Changing screens and loading a course, it unpacks with music still
        // playing, some of it making system calls without a wait. At the
        // defaults the audio thread then got a turn only every 100 ms or lost
        // 15 ms at each boundary, and the music broke up into static. The
        // first stays above any frame of play that waits for the GPU: at 15 ms
        // the shot meter fell from 60 frames a second to 30.
        .busy_charge_us = 40'000u,
        .starvation_catch_up_us = 50'000u,
        // 70 ms. At the default 46 a course load came within 3 ms of a gap.
        .audio_lead_frames = 3'072u,
        // A hole opens with only its wind and ambience, recorded at 6.7 kHz
        // and brought in from silence in one step: heard plainly, the mirror
        // images and the click were static.
        .smooth_voices = true,

        // A North American console: English, and cross confirms.
        .system_language = 1u,
        .confirm_button = 1u,

        // The game reads the frame back with the CPU (the portrait, the sharp
        // background behind the shot meter). With vsync that wait takes in the
        // display's refresh too and the shot meter runs at half speed.
        .readback_on_sync = true,
        .readback_depth = true,
        .no_vsync = true,
        // It draws 30 frames a second in play and 60 at the shot meter.
        // Blending up to 60 waits behind the read-backs above, so pictures
        // came at an uneven 45, and changing over after the meter jumped.
        .frame_blending = false,

        // No HD texture pack is offered: an AI-upscaled one was tried and
        // was not an improvement.
        .texture_packs = false,
    };
    return profile;
}

} // namespace portablekit
