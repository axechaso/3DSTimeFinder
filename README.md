# 3DSTimeFinder

RNG Tool to assist in RNGing with the Citra emulator. Currently supports:
- Gen 6/7 Stationary
- Gen 6/7 Event
- Gen 7 Wild
- Gen 7 IDs

## Gen 6 seed searches

In **Gen 6 Stationary** or **Gen 6 Event**, set **Start Seed** and **End Seed** as hexadecimal numbers between
`00000000` and `FFFFFFFF`. The search includes both endpoints. Use the same seed in both fields to search just
that seed, and set the frame range for your target.

The default range `00000000`–`FFFFFFFF` covers the entire 32-bit seed space. Set your filters before searching, as a
broad search can return enough results to use substantial memory.

In **Gen 6 Stationary**, select **3 IVs** only for encounters that guarantee three perfect IVs, and set **Shiny Charm** in
your profile to match your save. With the charm, adjacent frames can share a PID and IVs while having different ECs.

If you require a shiny and set all six IV filters to 31, matches are extremely rare with **3 IVs** unchecked and no
Shiny Charm. For the default frames 478–10000 with other traits unrestricted, a uniform RNG model predicts an average
of about nine matches across the full seed space. To scan in batches, start with `00000000`–`0FFFFFFF`, then try
`10000000`–`1FFFFFFF` and continue as needed. Each batch covers one-sixteenth of the seed space.

Double-click the eight-digit **Seed** in the first result column to copy it. Paste it into TinyFinder to find the
corresponding time.

## Gen 7 perfect IV searches

Gen 7 Stationary, Wild, and Event searches speed up automatically when all six IV filters require 31 and the encounter
rolls all six IVs randomly, with no guaranteed perfect IVs or fixed IVs. Use the time range and save profile as usual,
and set the encounter options to match the game's mechanics.

## Save profiles

In the Gen 6 or Gen 7 Profile Manager, create or edit a profile and choose **TSV / TRV** in the trainer information menu.
Enter the TSV in decimal (0–4095) and the TRV as one hexadecimal digit (0–F). Lowercase letters are accepted.

Existing profiles use **TID / SID**. You can switch a profile back to that mode to use its saved IDs.
Stationary and Wild searches use the selected profile's trainer information to determine shininess. Event searches use it
when **Your ID** is selected. Events with a fixed OT use the event's TID and SID.
