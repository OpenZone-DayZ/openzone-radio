# Contributing to OpenZone

Thanks for wanting to help. A few things to know before you open a pull request.

## Licence and rights

OpenZone is licensed under **CC BY-NC-SA 4.0** with an additional permission (see
`LICENSE` and `NOTICE`).

By submitting a contribution you agree that:

1. The contribution is your own work, or you have the right to submit it.
2. You assign copyright in the contribution to the project owner, or — where your
   jurisdiction does not permit assignment — you grant the owner an irrevocable,
   worldwide, royalty-free licence to use, modify, sublicense and relicense it,
   including under terms different from CC BY-NC-SA 4.0.

Point 2 exists so the project can be relicensed later without hunting down every
past contributor. Without it, a single unreachable contributor can freeze the
licence forever.

Contributions that carry code under a licence incompatible with CC BY-NC-SA 4.0
cannot be accepted. **GPL code in particular cannot go in.**

## Ground rules for the mod repositories

- **Do not invent DayZ API.** Every engine call must be checked against the
  unpacked game scripts. If you are not sure, unpack the PBO and look.
- **No text in code.** Every user-facing string goes through the stringtable.
  English is the base language.
- **The base pbo depends on Community Framework and OpenZone Core, nothing else.**
  What knows about the PDA lives in the separate glue pbo `@OpenZone_Radio_PDA`,
  with a hard `requiredAddons` on both sides. VPP Admin Tools is the exception
  (owner, 2026-12-02): the radio's page in the OpenZone window of VPP lives in
  `OpenZone_Radio/scripts/4_World/VPP` and `scripts/5_Mission/VPP`, every line
  under `#ifdef AVPPAdminTools` -- the name of VPP's CfgMods class, which the
  engine defines where VPP is loaded -- and nothing in `requiredAddons` names
  VPP, so a server without VPP never compiles it. Such a guard decides whether
  the code exists at all: a class from a mod that is not loaded still cannot be
  named, not even in a dead branch, so a runtime "use it if it is there" is not
  a thing you can write. Under the guard, a class of the other mod may be
  modded and subclassed without `requiredAddons`, whichever of the two compiles
  first (measured 2026-12-02 on the 1.30 diag client).
- **Never identify an item by inheritance from our own class.** Item classnames come
  from JSON so that admins can point the mod at items from any mod.
- Every `.ps1` file must be saved as **UTF-8 with BOM**, or Windows PowerShell 5.1
  reads it in the system codepage and the parser dies on non-ASCII.

## Before you open a pull request

- The mod compiles: server boot and client compile check both clean.
- No new warnings in the server log.
- If you added a config field, it has a default, a migration, and a line in
  `Validate()`.
