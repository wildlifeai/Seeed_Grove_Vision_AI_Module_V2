# Field tests, 14 to 20 December 2026

#### File: README.md
#### Author: Victor Anton, with Claude
#### 22 December 2026

## Status

Open. The report is written. The issues below are drafted and not yet filed.

## Outcome

Three field tests in my backyard: five cameras side by side (14 to 16 Dec),
seven cameras in a row (18 to 19 Dec) and the same seven spread around the garden (19 to 20 Dec).
The full results are in [REPORT.md](REPORT.md). In short:

- Cameras side by side wake each other at night with their infrared motion light: about 37,200
  photos in one night, nothing in them. Spread out, the same cameras made 73 night triggers.
- By day, moving sun and shadow made about 97% of the spread test's photos.
- Night photos are almost black: photo flash 5%, motion light 50%.
- Day and night switching (PR 325) works at dusk and dawn, and flips briefly in shade by day.
- The on-camera rat model fires on empty scenes.
- Units differ: card damage on two, a reset at start on two, and one that triggers about twice as often.

## Open items

Proposed issues, to be filed in the repository that owns each and linked here once filed.

| # | Repository | Issue | Report section |
|---|---|---|---|
| 1 | Seeed firmware | Night trigger flood: back off after repeated triggers with nothing new; the 5 to 7 s instant re-wake | Row test |
| 2 | Seeed firmware | Daytime triggers from slow sun and shadow changes | Spread test, Daytime |
| 3 | Seeed firmware | Day and night choice flips in shade during the day | Day and night switching |
| 4 | Seeed firmware | First colour burst after dawn is white | Day and night switching |
| 5 | Seeed firmware | Photo folders lost mid-run on two cards | Differences between the seven cameras |
| 6 | ww-mobile-app | Photo flash 5% against motion light 50%: pick one tested brightness (already in hand with the 0.0.77 release work) | Summary, point 5 |
| 7 | ww-mobile-app | Store each camera's settings with the deployment | What to change |
| 8 | ww-mobile-app | Two cameras reset at the start of a deployment; one left an extra 10-second deployment | Differences between the seven cameras |
| 9 | ww-website | Upload drops the last photos of a card and reports "stored" before storage | Card copy and upload |
| 10 | ww-website | Cloud AI: skip near-black frames, take Gemini out of the results-writing step, store its cost | Cloud AI |
| 11 | ww-website | Camera rat result stored as a species record; blank-species detections; people labelled animal | Cloud AI, False positives |
| 12 | ww-website | Flag a flood at the first LoRaWAN check-in | What to change |
| 13 | ww-hardware | Colour lens focus on six of seven units; pink or purple cast | Differences between the seven cameras |
| 14 | ww-hardware | WILD-SIFK triggers about twice as often as the other units | Differences between the seven cameras |

## Files

- [REPORT.md](REPORT.md): the report.
- `images/`: the five photo strips the report uses.
- `analysis/row-test/` and `analysis/spread-test/`: the scripts that read the card copies and
  produced the figures. Set `CARD_COPIES` paths at the top of each script to where the card
  copies are.
