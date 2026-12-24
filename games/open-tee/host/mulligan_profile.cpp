// Everything PortableKit has to be told about Hot Shots Golf: Open Tee
// (USA, UCUS-98614, disc version 2.00). The framework reads the rest out of
// the game's own executable.
//
// The numbers here were read off the player's disc: the disc id and title from
// PSP_GAME/PARAM.SFO, the hash from the file itself.

#include "profile.hpp"

#include "psprecomp/elf32.hpp"

namespace portablekit {
namespace {

// The executable names this folder ("UCUS98614").
constexpr SaveFolder kSaveFolders[] = {
    {"UCUS98614", "Game data", true},
};

} // namespace

const GameProfile &game() {
    static const GameProfile profile{
        .app_name = "MulliganNative",
        .project_name = "Mulligan",
        .env_prefix = "MULLIGAN",
        .data_organization = "Mulligan",
        .data_application = "UCUS98614",

        .disc_id = "UCUS98614",
        .disc_id_display = "UCUS-98614",
        .game_title = "Hot Shots Golf: Open Tee",
        // The disc carries the plain executable beside the encrypted
        // EBOOT.BIN (tag 0x08000000), so nothing has to be decrypted.
        .executable_path_on_disc = "PSP_GAME/SYSDIR/BOOT.BIN",
        .param_sfo_path_on_disc = "PSP_GAME/PARAM.SFO",
        .release_name = "the North American release, disc version 2.00",
        .encrypted_executable_sha256 = "10562db2befae7876709dca6afe2721bf1c077ca57423959d74102de8723108a",
        .executable_sha256 = "10562db2befae7876709dca6afe2721bf1c077ca57423959d74102de8723108a",
        .decryption_tag = 0u,
        .decryption_key = {},

        // A relocatable module (ELF type 0xFFA0); its image needs 0x2C5530
        // bytes of file data plus BSS, inside the 32 MiB of a PSP-1000.
        .load_base = psprecomp::kDefaultPspUserLoadBase,
        .guest_ram_bytes = 32u * 1024u * 1024u,
        .boot_path = "disc0:/PSP_GAME/SYSDIR/EBOOT.BIN",
        // No code overlay has been seen on the disc.
        .overlay_slots = {},

        .save_game_name = "UCUS98614",
        .save_folders = kSaveFolders,

        // A guess: the disc id. Ad hoc play has not been looked at.
        .adhoc_product_code = "UCUS98614",

        // Measured: 30 display lists a second on the course and in the menus.
        .frame_vblanks = 2,
        .starvation_interval = 5'000u,

        // A North American console: English, and cross confirms.
        .system_language = 1u,
        .confirm_button = 1u,

        // The golfer's portrait and the wind arrow are cut out of the frame with
        // the CPU: without this both are missing on the course.
        .readback_on_sync = true,
        .readback_depth = true,
        // With vsync the read-back above waits for the display as well, which
        // runs the shot meter at half speed in the sister game (Fairway).
        .no_vsync = true,
        .crisp_artwork = true,

        .texture_packs = false,
    };
    return profile;
}

} // namespace portablekit
