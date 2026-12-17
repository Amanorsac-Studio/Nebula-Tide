// ============================================================================
//  LicenseProduct.h -- what differs between the products that share this
//  licensing client. Everything else is the studio's standard, unchanged.
//
//  Nebula Tide X keeps its key in a folder of its own and asks for a proof
//  that names it: its keys start NEBU like Nebula Tide 1 and 2, so without the
//  name a key for either of those would open it.
// ============================================================================
#pragma once

namespace amanorsacstudio
{
namespace product
{
#if NEBULA_X
    inline constexpr const char* name    = "Nebula Tide X";          // folder, messages and the label on the stored key
    inline constexpr const char* entropy = "NebulaTideX/license/v1";
    inline constexpr const char* appId   = "nebulatidex";            // the store's catalog id; a proof must carry it as "app"
#else
    inline constexpr const char* name    = "Nebula Tide";
    inline constexpr const char* entropy = "NebulaTide/license/v1";
    inline constexpr const char* appId   = "";                       // not checked
#endif
    inline constexpr bool named = appId[0] != 0;
}
} // namespace amanorsacstudio
