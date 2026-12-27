// Morebs | Double Impact | Modified 2026-12-22 | GPL-3.0
#include "kamite/gene_costume.h"
#include "kamite/skins.h"
#include "../../runtime/ps2xRuntime/src/lib/ghcoop_input.h"
#include <cstring>

#include "kamite/function_hooks.h"
#include "kamite/log.h"
#include "ps2_runtime_macros.h"

#include <cctype>
#include <cstdlib>
#include <string>

namespace kamite::gene_costume
{
    namespace
    {
        // cCoreSave_getCostumeNo (self in a0): self->data ? data->costumeNo (+0xAE, a byte) : 0. Every read of the
        // number goes through it: the ELF's only byte loads at +0xAE are in it and in cCoreSave_setCostumeNo (which
        // keeps the old one as prevCostumeNo), and the 81 rel modules have none (Nov 29 scan). The numbers load these
        // body files (func_0030D5C8 / func_0030D8E0): 0 pl00, 1 pl02, 2 pl05, 3 pl0f, 4 pl07, 5 pl10, 6 pl0e, 7 pl11.
        // The odd numbers (1 pl02, 3, 5, 7) are the even ones' outfits with the same three motions swapped (pack entries
        // 3..8, identical in all four; pl02 also bares the tattooed arm): K, Nov 29: likely the last level's, not
        // costumes. So the pick replaces the outfit and keeps the save's odd bit (a last-level switch stays one).
        constexpr uint32_t kGetCostumeNo = 0x001FC0A8u;
        // cCoreSave_setCostumeNo (0x1FC0D8): called by no ELF code; in the rel modules by r000 (the shop room: the
        // costume seller, after message 0x102F's choice, when getCostumeNo differs from it, returning to 0x79C524), r801
        // (0 at 0x79953C) and r806 (the last level's odd switch). K (Nov 29): a costume bought from the seller is worn
        // whatever the launcher picked, so his call ends the pick for the rest of the run (the save's number from then on).
        constexpr uint32_t kSetCostumeNo = 0x001FC0D8u;
        constexpr uint32_t kSellerSetReturn = 0x0079C524u;
        int g_picked = -2; // -2: not read yet
        PS2Runtime::RecompiledFunction g_inner = nullptr;

        void onSetCostumeNo(uint8_t *, R5900Context *ctx, PS2Runtime *)
        {
            if (g_picked < 0 || GPR_U32(ctx, 31) != kSellerSetReturn)
                return;
            KM_INFO(Game, "Gene's costume: " << (GPR_U32(ctx, 5) & 0xFFu) << " from the costume seller: the launcher's pick ("
                                             << g_picked << ") ends for this run");
            g_picked = -1;
        }

        void getCostumeNo(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            const uint32_t ra = GPR_U32(ctx, 31);
            g_inner(rdram, ctx, runtime); // the save's own (0 with no save data)
            const auto saved = GPR_U32(ctx, 2) & 0xFFu;
            uint32_t number = seen(saved);
            // Double Impact: pl01's cloth solver and parent attachment use s0.
            // pl00's body initialization and update use s1. Other callers (story,
            // shop, saves) must see the real save value. Match the loaded DAT too:
            // the event jacket is initialized on the same actor with a different pack.
            const bool coat = ra == 0x10088Cu || ra == 0x100F64u;
            const bool body = ra == 0x1085A4u || ra == 0x1086CCu || ra == 0x1098D8u;
            if (ghcoop::enabled() && (coat || body))
            {
                auto word = [&](uint32_t at) {
                    uint32_t v;
                    std::memcpy(&v, rdram + at, sizeof(v));
                    return v;
                };
                const auto self = coat ? GPR_U32(ctx, 16) : GPR_U32(ctx, 17);
                for (int i = 0; i < 2; ++i)
                {
                    const auto actor = duoskin::actors[i];
                    if (actor < 0x100000 || actor > PS2_RDRAM_SIZE - 0x690 ||
                        self < 0x100000 || self > PS2_RDRAM_SIZE - 0x20d8 ||
                        (coat ? word(actor + 0x68c) : actor) != self ||
                        !duoskin::addr[i][coat] || word(self + 0x304) != duoskin::addr[i][coat])
                        continue;
                    if (ra == 0x100F64u && word(self + 0x20d0) != actor)
                        continue;
                    constexpr unsigned outfit[] = {0, 4, 6, 2, 0, 0, 0, 0, 0, 0, 0, 2};
                    const auto skin = duoskin::pick[i].load();
                    if (skin >= 0 && skin < 12)
                        number = outfit[skin] | (saved & 1u);
                    if (ra != 0x1098D8u && std::getenv("GHR_DUO_TEST"))
                        KM_INFO(Game, "Outfit P" << i+1 << " pick=" << skin << " costume=" << number << " via=" << std::hex << ra);
                    break;
                }
            }
            SET_GPR_U32(ctx, 2, number);
            ctx->pc = ra;
        }
    }

    int picked()
    {
        if (ghcoop::enabled()) return -1;
        if (g_picked == -2)
        {
            g_picked = -1;
            const char *character = std::getenv("KAMITE_CHARACTER");
            std::string who = character ? character : "gene";
            for (char &c : who)
                c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            const char *costume = std::getenv("KAMITE_COSTUME");
            if ((who.empty() || who == "gene") && costume && costume[0] >= '0' && costume[0] <= '7' && costume[1] == '\0')
                g_picked = costume[0] - '0';
        }
        return g_picked;
    }

    uint32_t seen(uint32_t saveValue)
    {
        return picked() >= 0 ? (static_cast<uint32_t>(picked()) & ~1u) | (saveValue & 1u) : saveValue;
    }

    void install(PS2Runtime &runtime)
    {
        if (!ghcoop::enabled() && picked() < 0)
            return;
        if (!runtime.hasFunction(kGetCostumeNo) || !(g_inner = runtime.lookupFunction(kGetCostumeNo)) ||
            !FunctionHooks::instance().replace(kGetCostumeNo, "cCoreSave_getCostumeNo (Gene's costume)", &getCostumeNo,
                                               ReplacementStatus::Native, "[Mods] Costume: the launcher's pick for Gene"))
        {
            KM_WARN(Boot, "Gene's costume: cCoreSave_getCostumeNo (0x1FC0A8) is not hookable: the save's own");
            g_picked = -1;
            return;
        }
        if (ghcoop::enabled()) return;
        if (!FunctionHooks::instance().observeEntry(kSetCostumeNo, "cCoreSave_setCostumeNo (the costume seller)", &onSetCostumeNo))
            KM_WARN(Boot, "Gene's costume: cCoreSave_setCostumeNo (0x1FC0D8) is not hookable: the seller's costumes stay under the pick");
        KM_INFO(Boot, "Gene's costume: " << picked() << " (the launcher's pick; the save's own number unchanged)");
    }
}
