# Wildlife Watcher camera field tests, 14 to 20 Dec 2026: results

#### File: REPORT.md
#### Author: Victor Anton, analysis with Claude
#### 22 December 2026

This is the public copy. The set-up photos, the per-unit health table and the cloud cost figures are in the team's internal copy.

## Summary

Before our visit to Singapore in early December, Nick and I built seven Wildlife Watcher cameras. We used them there as a showcase and they worked well. Over the last couple of weeks I have been testing the same seven cameras around my backyard, iterating over new versions of the mobile app and the camera software, and checking that the whole chain works together outdoors: the app setting up a camera, the camera taking photos on its own, the LoRaWAN messages reporting back, and the website uploading and analysing the photos.

Between 14 and 20 December 2026 I ran three tests in my backyard. This report is what I found and what I think we should change.

1. **Cameras placed side by side flood each other at night.** Seven cameras in a row took about 37,200 photos in one night, 98% of them in the dark with nothing moving. Each camera’s infrared motion light woke its neighbours.
2. **Spreading the cameras out removed the night flood with no other change.** The same seven cameras, firmware and settings took 73 night triggers in total, against about 12,000 in the row.
3. **By day, moving sun and shadow is now the main waste.** In the spread test about 97% of the 8,868 photos were daylight frames of shade moving across the scene.
4. **The cameras do catch animals.** A cat was photographed in colour at dusk, something came up to a lens at 02:06, and the first test caught every cat visit by day. No test has yet given a clear, identifiable animal photo at night.
5. **Night photos are almost black.** The photo flash is set to 5% while the motion light runs at 50%, so the sensor detects in a lit scene and photographs a dark one.
6. **Automatic day and night switching works at dusk and dawn**, within minutes of the sun, and no camera took colour photos in the dark. In shade it flips briefly to black and white during the day (3% of the spread test’s photos).
7. **The on-camera rat model is not usable yet.** It called 595 empty night frames a rat in the row test and scored an empty scene as a rat 501 times in the spread test.
8. **The cloud AI is cheap on GPU but slow to deliver.** Twenty minutes of GPU time covered 14,463 photos, but the results took 24.6 hours to arrive because of one step (Gemini).
9. **Units differ.** Two of seven cameras had no fault in any test. Two lost photos to card damage, two reset at start, and one triggers about twice as often as the rest.

The changes these results point to are listed under “What to change” near the end, grouped by who would make them. The proposed issues are listed in this folder's README.

## How the camera works, in brief

I use the terms below through the report.

- **Two sensors.** Each camera has a colour sensor (RP3) for daylight and a black and white sensor (HM0360) that sees infrared, for night. The firmware under test (Seeed PR 325, now issue 326) picks one automatically from a light reading taken every 30 minutes.
- **Trigger.** The black and white sensor watches for motion while the camera sleeps. When enough of the picture changes, the camera wakes, takes 3 photos one second apart, waits 2 seconds and goes back to sleep. One wake is one trigger, so one trigger is 3 photos.
- **Motion light.** At night an infrared light pulses about once a second while the camera sleeps, so the sensor can see motion. It was set to 50% brightness.
- **Photo flash.** A separate infrared setting used when the photo is taken. It was set to 5%.
- **On-camera model.** A small AI model scores each photo on the camera (person in the first test, rat in the other two). The score is written into the photo.
- **LoRaWAN check-in.** Every 4 hours each camera sends its photo count, battery and fault flags by radio.
- **Cloud AI.** After upload, the website runs each photo through Gemini (is there an animal?) and SpeciesNet on a GPU (where and which species).

All times are NZ daylight time, 24-hour.

## The three tests

|  | Five-camera trial | Row test | Spread test |
| --- | --- | --- | --- |
| Dates | 14 to 16 Dec, 36 hours | 18 Dec 20:38 to 19 Dec 08:13, 11.5 hours | 19 Dec 15:30 to 20 Dec 13:25, 22 hours |
| Cameras | 5 | 7 | The same 7 |
| Layout | Side by side, one scene | Side by side in a row, one patch of pavers | One camera per spot around the property |
| Firmware | 6 Dec build, one sensor per camera (3 colour, 2 black and white) | 18 Dec day and night build, both sensors, automatic switch | Same as the row test |
| On-camera model | Person | Rat, threshold 57% | Rat, threshold 57% |
| Photos | 36,885 on four cards | About 37,200 | 8,868 |
| Data | Staging | Dev (three cards uploaded) | Dev (all seven cards) |

Settings were the same on every camera in the row and spread tests: 3 photos per trigger, motion sensitivity medium, wake when 4 cells of the picture change, photo flash 5%, motion light 50%, light check every 30 minutes, automatic day and night switch on.

**Site and set-up.** I ran all the tests in my backyard. For the row test I put the seven cameras next to each other on a flat piece of decking timber, 40 cm above the ground, tilted 20 to 30 degrees down towards a patio of pavers. For the spread test I gave each camera its own spot and its own question, listed in the spread test table.

## Row test: seven cameras side by side

### Where the photos came from

| Period | Sensor in use | Photos, all seven | What happened |
| --- | --- | --- | --- |
| 20:38 to 20:46, dusk set-up | Colour | 642 | Me walking past while setting up: real motion |
| 20:46 to 05:46, night | Black and white, infrared on | 36,123 | A trigger every 15 to 18 s on six cameras and every 8 s on WILD-SIFK, at the same rate every hour |
| 05:46 to 08:10, daylight | Colour, infrared off | 9 | No triggers on any camera for 2 h 08 min |
| 08:10 to 08:13, collection | Colour | 126 | Me collecting the cameras; all seven trigger in the same seconds |

About 12,400 triggers, each saving 3 photos, became 37,200 files.

### Why: the cameras’ own infrared light

- **Triggers start and stop with the infrared.** In twilight at 20:50 each camera made 3 to 8 triggers per 10 minutes. In full dark at 21:10 it made 20 to 27. They stopped the minute each camera returned to the colour sensor, which also turns the motion light off.
- **One night frame in four is lit by another camera.** A camera’s own 5% flash gives an almost black photo (brightness 4 out of 255). But 21 to 29% of night frames on every camera show a bright patch (brightness 40 to 170). The patch sits left of centre on the leftmost camera and moves steadily to right of centre on the rightmost, following each camera’s place in the row.
- **Cameras trigger together.** When one camera triggers, a neighbour triggers in the same or the next second up to 1.6 times more often than chance.
- **A third of triggers are instant re-wakes.** On every camera 29 to 43% of triggers come 5 to 7 s after the previous one, the shortest possible cycle. The camera goes to sleep and is woken at once.
- **Nothing was there.** In about 100 night frames I checked by eye across all seven cameras there is no animal and no insect, only pavers and leaves.

### It was not the rain

It rained that night, but the rain did not drive the triggers. The weather model for the area (town level, not a gauge at the site) gives a dry evening until about 22:00, then about 14 mm between 22:00 and 05:00, with gusts of 40 to 46 km/h from 03:00. The photos agree: the pavers are matt at 21:15 and shine wet from about midnight.

The trigger rate ignores all of that. The seven cameras made 558 to 657 triggers per half hour in the dry first hour, 538 to 713 through the rain, and 622 in the dry half hour from 05:00. Triggers stopped when the motion light went off at dawn, while the wind kept blowing.

### Results per camera

Position is counted from the left of the row. Photo counts are each camera’s own counter.

| Camera | Position | Photos | Night triggers | Median gap, s | Frames lit by a neighbour | Rat at 57% or more | Battery, start to end, V | Faults |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| WILD-JEI5 | 1 | 4,458 | 1,387 | 17 | 26% | 0 | 4.71 to 4.60 | Card damaged: about 135 photos lost around 02:10 to 02:31 |
| WILD-HJGV | 2 | 4,269 | 1,327 | 18 | 25% | 16 | 5.99 to 5.85 | Card damaged: about 125 photos lost around 03:12 to 03:36. Reset at start. Deployment not ended in the app |
| WILD-DKOB | 3 | 3,897 | 1,232 | 18 | 25% | 67 | 6.40 to 6.17 | None |
| WILD-SIFK | 4 | 10,506 | 3,460 | 8 | 27% | 167 | 5.39 to 5.17 | None, but 2.5 times the photos of the others |
| WILD-C2LD | 5 | 3,960 | 1,286 | 18 | 23% | 66 | 6.40 to 6.15 | None |
| WILD-DJUU | 6 | 5,085 | 1,671 | 17 | 23% | 101 | 6.40 to 6.13 | Reset at start |
| WILD-CAAE | 7 | 5,055 | 1,675 | 15 | 23% | 178 | 6.40 to 6.13 | None |

### What one night of flooding cost

| Resource | Row test | Comment |
| --- | --- | --- |
| Card storage | 1.4 GB across seven cards, 37 KB a photo | Not the limit: a 32 GB card lasts 75 nights even at WILD-SIFK’s rate |
| Battery | Fresh cells fell from 6.40 V to about 6.15 V in one night. A camera was awake 2 to 2.6 of the 9 dark hours (WILD-SIFK 5.3) | About twice the drain of the quiet camera in the five-camera trial. This is the resource a flood really spends |
| Card wear | 43 to 103 new folders and 4,000 to 10,500 files a night | Two cards lost folders mid-run |
| Upload and database | 37,000 photo rows for one night | About 27,000 of them near black, with nothing to detect |

## Spread test: the same cameras around the property

| Camera | Place and set-up | What it was there to learn | Photos | Triggers | Night triggers (20:30 to 06:30) |
| --- | --- | --- | --- | --- | --- |
| WILD-HJGV | On the apple tree, facing pavers | More about sun, shadow and moving vegetation | 3,579 | 997 | 8 |
| WILD-SIFK | Flat patio with pavers (chimenea area) | A comparison with the row test: the same kind of scene with one camera alone | 2,184 | 529 | 34 |
| WILD-DKOB | Facing the bucket, about 90 cm above the ground | Whether animals check the bucket without entering | 1,398 | 383 | 13 |
| WILD-JEI5 | Inside the bucket, facing straight down at a gridded wooden disc with a piece of kiwifruit | A baited, enclosed view with few shadows | 597 | 175 | 2 |
| WILD-C2LD | By the carpark, facing concrete | Day and night switching and the colour camera in bright light; only blowing leaves expected | 564 | 176 | 16 |
| WILD-DJUU | Inside the small shed | Whether rats or mice move around the gardening tools | 540 | 156 | 0 |
| WILD-CAAE | Under the house, facing straight down at a gridded wooden disc with a piece of kiwifruit | A baited view in a dark, sheltered spot | 6 | 2 | 0 |

The apple tree camera is tied on with a cord. The patio, carpark and shed cameras are on brackets, tilted down.

WILD-DKOB looks down at the upturned bucket. WILD-JEI5 is inside it, out of sight, and animals enter through the small gap cut at the base.

What each placement answered:

- **Patio, one camera alone:** 34 night triggers against 3,460 for the same unit in the row. This is the comparison I set it up for.
- **Apple tree:** the heaviest camera, almost all of it dappled shade by day.
- **Bucket pair:** the cat passed the bucket at dusk and something came to the outside camera at 02:06. The camera inside the bucket had only 2 night triggers, so there is no sign that anything went in.
- **Carpark:** switching behaved, with one brief daylight flip. Its colour photos are washed out like the others.
- **Shed:** no night triggers, so no sign of rats or mice in 22 hours.
- **Under the house:** 2 triggers in the whole test, none at night, so no sign of a visit to the bait.

### The night flood is gone

There were 73 night triggers across all seven cameras, against about 12,000 in the row test. Nothing else changed, so the flood was the cameras lighting each other. The one pair still facing each other shows the mechanism: in the second frame of the 02:06 strip below, the bright crescent is the bucket camera’s flash seen by WILD-DKOB.

### Animals

A black cat walks past the bucket at 20:39, in colour, over six frames.

![A black cat walking past the bucket, four frames from WILD-DKOB at 20:39](images/p1_cat.jpg)

At 02:06 to 02:07 something comes right up to WILD-DKOB’s lens. It is too close and overexposed to name.

![Night frames from WILD-DKOB at 02:06 to 02:07: an animal at the lens, and the bucket camera's flash as a bright crescent](images/p2_night_visitor.jpg)

Most of WILD-SIFK’s 34 night triggers fall between 01:10 and 01:16 and show one small bright thing moving near the lens, most likely an insect. WILD-C2LD has a single bright shape at 01:33 (last frame).

![Three WILD-SIFK night frames with a small bright object near the lens, and one WILD-C2LD frame with a bright shape](images/p3_insect.jpg)

### Daytime: sun and shadow

About 97% of the photos are daylight, and every frame sampled shows only moving sun and shadow: dappled shade under the apple tree, a shadow edge crossing the chimenea pavers, sun stripes through the fence at the bucket. Many arrive as instant re-triggers, in bursts of 6 or 9 photos. I checked about 250 frames on contact sheets, so “no animal by day” is a sample, not a full count.

![Daytime triggers: dappled shade at the apple tree (two frames), a shadow across the chimenea pavers, sun stripes at the bucket](images/p4_shadows.jpg)

### Other things the photos show

- **The rat model fires on the empty bucket scene.** 501 of WILD-DKOB’s 1,398 photos score 57% or more with nothing there. One cat frame scores 100%.
- **Colour photos are washed out with a pink or purple cast** on every camera.
- **Under the house is simply quiet:** 2 triggers in 20 hours.

## Five-camera trial, and what changed since

The five-camera trial ran on the older firmware, where each camera had one fixed sensor. I wrote that one up separately (see Sources). The points that matter here:

|  | Five-camera trial, 14 to 16 Dec | Row test, 18 to 19 Dec |
| --- | --- | --- |
| Night triggers, colour cameras | Every 6 s, the fastest possible, giving blank grey frames | None: no camera uses the colour sensor at night |
| Night triggers, black and white | Every 89 s on the one black and white camera, whose neighbours were not pulsing | Every 15 to 18 s, with six neighbours pulsing |
| Daytime | Every cat visit caught (8 visits), some sun and shade triggers | No triggers in 2 h of daylight |
| AI processor stalls | 2 of 3 colour cameras stopped after 2.2 and 4.5 hours | None, 0 AI failures |
| Cards | 1 failed (chipped card) | 2 damaged mid-run |
| On-camera model false alarms | 67% of photos called person | 1.6% of night photos called rat (595), all on frames lit by a neighbour |
| LoRaWAN | 4 of about 90 check-ins lost; counts match cards | Check-ins from all seven; counts match the five sound cards |

- The day and night firmware removed the worst case: no colour camera floods at 6 s, and no AI processor stalled.
- Neighbours multiply the rate. A black and white camera among quiet neighbours triggered every 89 s; among six pulsing neighbours, every 18 s; alone in the spread test, a handful of times a night.

## Day and night switching

- **Dusk and dawn work.** In the row test six cameras switched to black and white within 15 seconds of each other at 20:46 and back between 05:44 and 05:47. Sunset and sunrise were about 20:45 and 05:51. The late ones were WILD-JEI5 at dusk (20:51) and WILD-SIFK at dawn (05:52).
- **No camera took a colour photo in the dark** (22:00 to 05:00) in either test.
- **Dark places are handled sensibly.** The camera under the house stayed black and white for the whole spread test.
- **Brief flips in daylight.** In the spread test six of seven cameras flipped to black and white during the day and back, 26 times in total, 294 photos (3%). The frames are bright, so it was not dark. Most flips last seconds (apple tree, chimenea); in the shed and bucket they last 4 to 8 minutes. The likely cause is the light reading dipping under the threshold when a shadow passes. That is my interpretation, not a measurement.
- **The first colour photos after dawn are white** on every camera: the colour sensor starts from the exposure it saved at dusk. The third photo of the burst is usable.

![The same scene in colour and in black and white within minutes: the small shed (WILD-DJUU) and inside the bucket (WILD-JEI5)](images/p5_flips.jpg)

The mode is only visible when a photo is taken, so switch times in the spread test are not known to the minute.

## Differences between the seven cameras

Six of seven cameras behaved alike on the same scene: same settings, firmware, hourly rate and switch times, and clocks within a second or two. The differences that remain do not come from a setting.

| Difference | What was seen | Likely source | How sure |
| --- | --- | --- | --- |
| WILD-SIFK takes 2.5 times the photos | A trigger every 8 s in the row against 15 to 18 s. Also the heaviest camera in the five-camera trial and second heaviest in the spread test | The unit, or its place in the middle of the row | Not known |
| Colour photos sharp on one camera only | WILD-C2LD scores 234 on the sharpness measure; the other six 13 to 30 on the same scene | Hardware: where each colour lens rests (Seeed issue 309) | High that it is the lens |
| Black and white sharpness in two groups | WILD-JEI5, C2LD and DKOB score 185 to 245; the other four 360 to 430 | Hardware: lens focus or haze on the window | Medium |
| Two cameras reset at the start | WILD-DJUU and WILD-HJGV report one reset from their first check-in, and each has 6 photos with no date | Firmware or app at deployment | Cause not known |
| Two damaged cards | WILD-JEI5 and WILD-HJGV each lost a photo folder mid-night while still running and counting | Card, or firmware under heavy writing. WILD-JEI5 also ran on the lowest battery | Not known |
| Rat detections from 0 to 178 | All on frames lit by a neighbour | The model, not the camera | High |
| Batteries started uneven | 100% on four, WILD-HJGV about 6.0 V, WILD-SIFK 70%, WILD-JEI5 58% | Set-up | High |


## Cloud AI on the row test photos

I uploaded three row-test cards to dev: WILD-DJUU (5,085 photos), WILD-CAAE (5,055) and WILD-JEI5 (4,323), 14,463 photos. No animal passed any camera that night, so every night-time animal or rat result is a false one. The only real subjects are my legs and feet at set-up and collection.

### Time

|  | Figure |
| --- | --- |
| Upload finished | 19 Dec, about 10:00 |
| GPU run started | 19 Dec, 12:17 |
| Last results written | 20 Dec, 12:53, 24.6 hours later |
| GPU model time | 1,212 seconds for all 14,463 photos (0.08 s per photo) |
| Results batches | 255, about 57 photos each |
| Time to write one batch | 13 minutes, the limit of the function that writes it |
| Gemini answers during the run | 1,012 of 14,463 photos (7%) |

The GPU is neither the cost nor the delay. The day was spent writing results, because each batch waits on Gemini until its time limit and gives up with about 4 of 57 photos answered. This looks like a rate limit on the dev Gemini key; I did not read the server logs to confirm it. Gemini’s own cost is not stored in the database.

### False positives

| Night frames (black and white) | Photos | SpeciesNet animal | SpeciesNet human | Camera rat model |
| --- | --- | --- | --- | --- |
| Dark, own 5% flash only (brightness under 8) | 9,273 | 0 | 0 | 0 |
| Dim (8 to 14) | 997 | 2 | 1 | 0 |
| Lit by a neighbour (15 to 59) | 2,420 | 50 | 12 | 75 |
| Washed out by a neighbour (60 and over) | 1,506 | 31 | 23 | 264 |

- **Dark frames are harmless but wasteful.** 64% of the night photos are near black, no model saw anything in them, and they still went through every step.
- **Every false positive is on a frame lit by another camera.** SpeciesNet called 83 night frames animal and 36 human, at low confidence (average 0.3).
- **The camera’s rat result is stored as a species record.** 365 photos are on dev as *Rattus rattus*. In production these would be false rat records.
- **Gemini was right about the scene but labels people as animals.** Its blanks are all correct, and its 9 animal answers are all my legs and feet.
- At set-up, 156 of 176 colour frames were flagged human, which is correct.

On dev, the steps that combine the models into one verdict per photo and that measure image quality are switched off, so nothing used brightness to skip a frame.

## Card copy and upload

I checked these figures for the spread test on dev on 21 Dec at 20:40.

- I checksum-verified each card before clearing it. Six of seven deployments on dev match their cards exactly.
- **WILD-DKOB is 2 photos short (1,396 of 1,398).** The missing two are the last two photos on the card, `B2720630` and `B2720650`, taken at 13:25 on 20 Dec. The upload dropped the tail of the last folder.
- **The website reported “stored” before the photos were stored.** When WILD-HJGV’s upload finished, one batch of 10 photos was missing although all 358 upload jobs reported 10 images stored. The batch appeared later.
- One batch waited 8 minutes in the queue.
- Photos taken before a deployment starts (1 to 4 per card) and photos with no date are not stored.

## What to change

The proposed issues are listed in this folder's README.

### Placing cameras (field practice, now)

1. Never point two cameras at the same ground, or at each other, at night.
2. Keep moving shade out of the frame: no dappled tree shade, fence-slat stripes or shadow edges across the view.
3. Keep the lens at least an arm’s length from where animals pass.
4. Start every camera on fresh, matched batteries and a sound card.

### Mobile app

5. **Fix the brightness mismatch.** The app sets the photo flash to 5% and the motion light to 50%. A bench run at 1 to 2 m should pick one brightness that gives a readable photo and use it for both. A lower motion light also reaches neighbours less and saves battery.
6. **Record what each camera was set to** with the deployment. The card is the only record today, and ending a deployment clears part of it.
7. Look at why two cameras reset at the start of a deployment, and why WILD-C2LD left an extra 10-second deployment.

### Camera firmware

8. **Stop a flood on the camera.** Any of these would have cut the row night by 80% or more: a trigger budget per hour; a longer wait before re-arming after several triggers with nothing new; saving one photo, not three, when the frame is near black. The 5 to 7 s instant re-wake is the first thing to look at.
9. **A daytime filter for slow light changes**, because sun and shadow made about 97% of the spread test’s photos.
10. **Hold the day or night choice steady in shade**, so a camera does not flip during the day.
11. Fix the white first colour burst after dawn, and investigate the folders lost mid-run on two cards.

### Website and cloud AI

12. **Do not send near-black frames to any model.** Each photo already carries its brightness. Marking night frames under about 8 as blank at upload would have removed 64% of the work. Test the cut on real animal photos first.
13. **Take Gemini out of the results-writing step.** Ask it afterwards, only about frames another model flagged, and once per trigger instead of once per photo.
14. **Do not store the camera’s rat result as a species record on its own.** Keep it as a signal until the cloud agrees.
15. Treat a detection whose species answer is blank as blank, and map people to human in the Gemini step.
16. **Flag a flood at the first check-in.** More than about 300 photos in 4 hours with no detections is a flood. Every camera in the row had passed 1,700 by its first night check-in.
17. **Fix the upload:** the last photos of a card must not be dropped, and “stored” must mean stored.
18. Store Gemini’s cost and the writing time per run next to the GPU seconds, so the cost per photo is complete.
19. Switch on the combined verdict and image quality on dev and replay the row night. It is a ready-made test set: 14,196 night photos known to hold no animal.

### Hardware

20. Run the focus test on all seven colour lenses (one of seven is sharp).
21. Find out why WILD-SIFK triggers more: one night beside a healthy unit on the same scene.
22. Look at the pink or purple cast on colour photos.

## Not proven yet

- **Whether a small animal is detected and photographed clearly at night.** No test has shown one. With the flash at 5%, a rat at 1 m would be hard to see.
- **How much of the row flood was each camera’s own light.** The spread test shows a lone camera is quiet, but the scenes were different.
- **Whether anything real was missed.** I only checked about 100 of 36,123 row-test night frames and about 250 of 8,868 spread-test frames by eye.
- **What damaged the two cards.**
- **Which colour lens is correctly focused.** Sharpness numbers compare cameras on the same scene only.
- **The Gemini rate limit** as the cause of the 24-hour wait.

## Sources and method

- **Card copies:** a full copy of each of the seven cards from the row test and the spread test. I read every photo’s embedded data (about 37,000 and 8,900 files) with each card’s settings file.
- **Dev database, read only:** deployments, LoRaWAN check-ins, photos, AI results and jobs.
- **Firmware and app:** Seeed PR 325 (issue 326) for the setting meanings and the sleep-time motion light; mobile app `dev` for the 5% and 50% defaults.
- **Five-camera trial:** my separate five-camera field trial report of 16 Dec.
- **Weather:** Open-Meteo hourly model for the area.
- **Working files:** the scripts are in `analysis/` beside this report. The photo indexes and contact sheets are kept with the card copies, not in this repository.

Method: a trigger is a run of photos less than about 3 s apart. A night frame counts as lit by a neighbour when the brightness the camera recorded is 15 or more, against 3 to 5 for its own flash. Times come from each photo’s own clock, set by the app at deployment. I did not change any card, database or repository for this report.
