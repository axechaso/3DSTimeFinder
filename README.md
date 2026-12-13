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
broad search can return enough results to use substantial memory. For a high-IV shiny search, start with
`00000000`–`00000FFF`. If you want more matches, continue in batches starting at `00001000`.

Double-click the eight-digit **Seed** in the first result column to copy it. Paste it into TinyFinder to find the
corresponding time.

## Save profiles

In the Gen 6 or Gen 7 Profile Manager, create or edit a profile and choose **TSV / TRV** in the trainer information menu.
Enter the TSV in decimal (0–4095) and the TRV as one hexadecimal digit (0–F). Lowercase letters are accepted.

Existing profiles use **TID / SID**. You can switch a profile back to that mode to use its saved IDs.
Stationary and Wild searches use the selected profile's trainer information to determine shininess. Event searches use it
when **Your ID** is selected. Events with a fixed OT use the event's TID and SID.
