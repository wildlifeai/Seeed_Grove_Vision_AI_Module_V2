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

Filed 29 Dec 2026. The other findings were either judged not needed or belong to an issue that already exists.

| Repository | Issue | Report section |
|---|---|---|
| ww-mobile-app | [731](https://github.com/wildlifeai/ww-mobile-app/issues/731): two cameras reset at deployment start; one left an extra 10-second deployment | Differences between the seven cameras |
| ww-website | [776](https://github.com/wildlifeai/ww-website/issues/776): camera rat result stored as a species record; blank-species detections; people labelled animal | Cloud AI, False positives |
| ww-website | [777](https://github.com/wildlifeai/ww-website/issues/777): flag a flooding camera from its LoRaWAN photo count | What to change |
| ww-website | [768](https://github.com/wildlifeai/ww-website/issues/768) (comment): photos missing after upload | Card copy and upload |

Covered by existing issues: day and night switching (#326), colour lens focus (#309), colour cast (#172), card corruption (#333), Gemini in the results step (ww-website 721, 531), near-black frames (ww-website 164).

## Files

- [REPORT.md](REPORT.md): the report.
- `images/`: the five photo strips the report uses.
- `analysis/row-test/` and `analysis/spread-test/`: the scripts that read the card copies and
  produced the figures. Set `CARD_COPIES` paths at the top of each script to where the card
  copies are.
