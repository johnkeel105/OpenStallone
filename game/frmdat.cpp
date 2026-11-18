// OpenStallone — sprite frame geometry lookups (CLIFHANG.S
// frmdat tables, extracted into frmdat.h by
// tools/gen_frmdat.py). These back the frame builder's
// PlrFrmInfo / NmeFrmInfo hooks: given a frame number, return
// its picture size in cells. Out-of-range frames report false,
// as the frame code expects.

#include "game/frmdat.h"

#include "game/enemies.h"

namespace openstallone {

bool PlrFrmInfo(int frm, int& wCells, int& dCells) {
  if (frm < 0 || frm >= static_cast<int>(std::size(kPlrFrmdat)))
    return false;
  const uint16_t dims = kPlrFrmdat[frm];
  wCells = dims >> 8;
  dCells = dims & 0xff;
  return true;
}

bool NmeFrmInfo(int tableId, int frm, int& wCells, int& dCells) {
  if (tableId < 0 || tableId >= 16) return false;
  const std::span<const FrmInfo> tab = kNmeFrmdat[tableId];
  if (frm < 0 || frm >= static_cast<int>(tab.size())) return false;
  wCells = tab[frm].dims >> 8;
  dCells = tab[frm].dims & 0xff;
  return true;
}

}  // namespace openstallone
