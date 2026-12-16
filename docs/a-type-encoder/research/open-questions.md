# Open questions: the DSP side

The DSP-side questions this write-up leaves open, numbered A1, A2, … in the form of audio-circuits `docs/cat22/unresolved.md` and `docs/cat22/unresolved-card-model.md`: each gives the question, what it blocks and what would close it. None is decided here.

- Circuit questions stay in audio-circuits and are cited by their ids there (U1-U37), at the audit commit `a53fdee55c0750528b93aba15ee6fc7ce9d9c344` unless another commit is named.
- Each entry names the task whose ledger "carry" item it records, and the section where the evidence is.
- The operator decisions these questions wait on are listed in [`README.md`](README.md), "Operator proposals", and the decisions in its "Operator decisions".
- Every figure is quoted from the section and data file named beside it. No figure here is new.

## The control path: the C3, C4 and C6 failures

### A1. Why the model compresses about 3 dB too early: the detector or the gain law's onset

- **Question.** The block model's compression curve sits about 3 dB lower in level than C3's ([`plausibility.md`](plausibility.md), "C3 and C4: the onset of compression"). At 1 kHz stock it reaches the fixture's −40 dBV boost near −43 dBV; the stock mean error is −1.46 dB at −45 dBV, −2.29 dB at −40 dBV and −1.80 dB at −35 dBV, and the worst cell within the band limit is −2.70 dB (studio trick, 9 kHz, −40 dBV). C4 repeats it (−2.88 dB, stock, 10 kHz, −40 dBV). The low-level and high-level gains agree, and the gain law reproduces the sweep within 0.17 dB as a function of control voltage. What is wrong is how much control voltage a level produces, or how that voltage meets the law's onset in a running loop. Before request (b), no fixture recorded the control voltage, so the data could not tell the detector (A2, A3) from the gain law's onset. Request (b) has since been answered and compared ("Since compared", below).
- **Blocks.** C3 and C4 agreement; the detector and gain labs of Milestone 2; the choice between the block model and the hybrid fallback (design §3). C6 too, since its −50 to −40 dBV steps straddle the onset (A5).
- **Would close it.** The control-line voltage V(control) from audio-circuits at a few C3 cells (stock, 1 kHz, −45, −40 and −30 dBV), compared with the model's. The loop is closed, so a wrong gain law also shifts the control voltage: the readings can support or weaken the detector and gain-law hypotheses, but cannot by themselves isolate the cause. The comparison plan does that ([`control-voltage-request.md`](control-voltage-request.md), "Expectations"). That is a new audio-circuits request (no U id yet), used to localise the fault, not as fitting data. A partial answer is available inside acfx: sensitivity runs of the block model with the detector's Estimated elements replaced. These are not scored and not adopted. The operator decided (2026-12-12, [`README.md`](README.md), proposal P8) to run them first, as option (c), and to make the audio-circuits request only if a gap remains. Six variants have been run ([`plausibility.md`](plausibility.md), "Sensitivities"; [`data/detector-sensitivity-report.txt`](data/detector-sensitivity-report.txt)). Against the block model's −2.291 dB stock mean error at −40 dBV, with 232 of 568 stock cells failing:
  - the amplifier-gain correction (A2) gives −1.752 dB (209 of 568);
  - the exponential rectifier (A3) gives −1.366 dB (190 of 568);
  - the two combined give −0.742 dB (101 of 568; 30 of 497 within the band limit);
  - making the pre-integrator and integrator diodes exponential as well leaves C3 practically unchanged (−1.367 dB without the gain correction, −0.742 dB with it, and the same cell counts), and moves C6 at 48 kHz from 1 to 6 of 18 cells within ±10%, or from 3 to 7 of 18 with the gain correction. Dn07's law there is the SFD108 stand-in, on which no threshold claim rests.

  **A gap remains.** With every detector diode exponential and the gain correction, 30 of 497 stock C3 cells within the band limit still fail, and C6 has only 7 of 18 judged cells within ±10%. So, under P8, the next step is the audio-circuits request above, compared with the model's control voltages in the report (stock, 1 kHz, −45, −40 and −30 dBV, per band; at −40 dBV the block model gives 2.985860, 3.477723, 3.054281 and 2.962354 V in bands 1-4). No variant is adopted, and no figure here is a pass of C3 or C6. Request (b) has since been answered and compared ("Since compared", below; [`plausibility.md`](plausibility.md), "Control voltage against the card"); what follows for A1 is the operator's call.

  The request is [`control-voltage-request.md`](control-voltage-request.md).
- **Since compared.** The card's control voltage is vendored as a diagnostic fixture, not fitting data and not an acceptance curve ([`control-voltage.json`](../../../tests/fixtures/a-type-encoder/control-voltage/control-voltage.json); [`VENDORED.md`](../../../tests/fixtures/a-type-encoder/control-voltage/VENDORED.md)). It is compared with the model's control voltage under each of the six detector variants at stock, 1 kHz, −45, −40 and −30 dBV ([`data/control-voltage-comparison.txt`](data/control-voltage-comparison.txt), model fingerprint 077f13213db8e0f0; [`plausibility.md`](plausibility.md), "Control voltage against the card"; the six variants with the detector elements are under "Since compared (detector elements)", below). The rules are decision 3 of the operator-approved plan. They are screening thresholds: they sort outcomes for reading, and none is a measured uncertainty of these nodes. The loop is closed, so each reading supports or weakens a hypothesis; it does not find a cause.
  - **(i) Baseline.** The model's rest is mapped by construction onto the gain law's baselineControlV, which is the card's own unforced operating point (the first row of the card's gain-stage sweep). So (i) compares two card results, the sweep's held .op and the card's zero-signal transient mean: they differ by +0.0000 mV in all four bands (the vendored control-voltage.md prints the zero-signal mean minus the unforced .op as -7.34e-12, -1.37e-10, -7.24e-11 and -6.24e-11 V in bands 1 to 4 (its sign: zero-signal minus .op, the reverse of (i)'s)), and (i) agrees. That tests A3's mapping assumption card against card; it says nothing about the model's detector rest (A3).
  - **(iii) The gain law at the card's own operating point.** This is an operating-point proxy, not an isolation of the gain law: the open-loop law at the mean control voltage need not reproduce a closed-loop RMS ratio. The residual does not agree (over 0.5 dB) at −45 dBV band 1 (+1.0790 dB), −45 dBV band 4 (+0.7400 dB, near the boundary) and −40 dBV band 1 (+0.5998 dB, near the boundary). In those three cells the law's ripple spread is +0.0000 dB, so the reading is "supports the gain law in the running loop as a cause", for every variant. A 0 dB spread passes the ripple test trivially, because the law is flat below its knee across the whole ripple; it is not a measured small spread. The other nine cells agree; the largest of them is +0.4117 dB (−40 dBV band 4, near the boundary).
  - **(iv) Compressor input level.** It agrees in every cell under every variant (model minus card +0.0680 to +0.1638 dB), so the reading "supports the level path ahead of the compressor" applies nowhere.
  - **(ii) Rise.** Every cell is eligible (excluded 0 of 12 for each variant). (ii) agrees in 0 of 12 eligible cells for block-model, 2 of 12 for gain-corrected, 8 of 12 for exponential-rectifier and exponential-all, and 9 of 12 for gain-corrected-exponential-rectifier and gain-corrected-exponential-all. Every difference is positive: in every cell the model's rise is larger than the card's. Band 3 does not agree under any variant (ratio 1.1119 to 3.6442). The gain effect (positive: the model loses gain relative to the card) is non-zero only in band 2: under block-model +2.8430, +2.7774 and +2.3354 dB at −45, −40 and −30 dBV, beside A1's offset of about 2-3 dB; under gain-corrected-exponential-rectifier +0.4738, +0.6255 and +0.5747 dB. Every other gain effect is +0.0000 dB because the gain law is flat below a control-voltage knee; that is the law's result, not a measured agreement.
  - **Readings, per variant.** In the three (iii) cells above, every variant reads "supports the gain law in the running loop as a cause". Elsewhere:
    - block-model: "supports the detector, under this variant, as a cause of A1" in the other nine cells;
    - gain-corrected: the same, except −45 and −40 dBV band 2, where no reading applies;
    - exponential-rectifier and exponential-all: "supports the detector, under this variant, as a cause of A1" in band 3 at all three levels and band 4 at −30 dBV; no reading applies in band 2 at all three levels, band 4 at −40 dBV and band 1 at −30 dBV;
    - gain-corrected-exponential-rectifier and gain-corrected-exponential-all: "supports the detector, under this variant, as a cause of A1" in band 3 at all three levels only; no reading applies in band 2 at all three levels, band 4 at −40 and −30 dBV and band 1 at −30 dBV.

    No cell reads "weakens" or "unresolved". No variant is adopted and nothing is tuned from these outcomes. What follows for A1 is the operator's call.
- **Next (operator delegated the choice, 2026-12-13).** Measure rather than tune: the detector's stage-by-stage voltages in the running card, at the same runs ([`detector-stages-request.md`](detector-stages-request.md)). They would place band 2's remaining excess rise in the amplifier (A2), the rectifier (A3) or the integrator. No variant is adopted meanwhile.
- **Since compared (detector stages).** The card's detector stages are vendored as a diagnostic fixture, not fitting data and not an acceptance curve ([`detector-stages.json`](../../../tests/fixtures/a-type-encoder/detector-stages/detector-stages.json) and its traces; [`VENDORED.md`](../../../tests/fixtures/a-type-encoder/detector-stages/VENDORED.md)). The model's stages are set beside the card's at 1 kHz, −45, −40 and −30 dBV, per band, two ways: in open-loop replay, each model stage driven by the card's own input to that stage (R1-R3), and in the closed loop under each of the six detector variants (C) ([`data/detector-stages-comparison.txt`](data/detector-stages-comparison.txt), model fingerprint 077f13213db8e0f0; [`plausibility.md`](plausibility.md), "Detector stages against the card"; the detector elements are under "Since compared (detector elements)", below). The rules are decision 4 of the operator-approved plan ([`2026-12-13-a-type-encoder-detector-stages-comparison.md`](../../superpowers/plans/2026-12-13-a-type-encoder-detector-stages-comparison.md)). They are screening thresholds: they sort outcomes for reading, and none is a measured uncertainty of these nodes. Each stage difference is carried to the control line at the card's own later transfer ratios and turned into a gain effect in dB at the card's operating point (positive: the model loses gain relative to the card). A stage agrees when its gain effect is at most 0.25 dB; a gain agrees within ±0.25 dB. A stage reading comes only from an eligible, discriminating row; it supports or weakens a hypothesis, and does not find a cause.
  - **Eligibility and discrimination.** No row is excluded in R1, R2 or (C). R1's gains, and (C)'s Thevenin mix and running gain, are not subject to the discriminating rule. Among the rows that are (R2, and (C)'s rises and rectifier efficiency), only band 2 gives discriminating rows. In bands 1, 3 and 4 the gain law is flat over each row's own line-equivalent difference (+0.0000 dB), or the card's rise is under 10 mV, so those R2, rise and efficiency rows read "not discriminating at this level". That is the law's result, not a measured agreement.
  - **(R1) Amplifier gain.** In every band and level, from both splitter outputs, the card's Thevenin gain agrees with the corrected gain (21.2886 dB) and not with the ideal (22.2586 dB). The card's gain is 21.1199 to 21.1265 dB from the emitter and 21.0924 to 21.0992 dB from the collector. The ideal gain is +1.1321 to +1.1663 dB above it, and the corrected gain +0.1621 to +0.1963 dB, each near the boundary. Every R1 reading is "the card's gain agrees with the corrected" (A2).
  - **(R2) The rectifier stage as modelled** (law, with Cn08/Cn09 and Rn33/Rn34 omitted). Band 2, gain effects of tp67 and tp66 at −45 / −40 / −30 dBV:
    - pwl: "supports the rectifier stage as modelled, under this law, as a source of the excess" at every level (tp67 +5.9359, +4.8749 and +2.7650 dB; tp66 +5.9907, +4.9216 and +2.8004 dB). The model's tp67 rise is +26.56 %, +23.93 % and +18.56 % above the card's.
    - exponential-rectifier: not discriminating at −45 dBV (the law is flat over the tp67 row's +4.2945 mV); "supports ..." at −40 dBV (tp67 +0.2975, tp66 +0.3574 dB); "weakens the rectifier stage as modelled, under this law, as a source of the excess" at −30 dBV (tp67 +0.2105, tp66 +0.2499 dB). All four are near the boundary.
    - exponential-rectifier-and-pre: not discriminating at −45 dBV; "supports ..." at −40 dBV (tp67 +0.2986, tp66 +0.3586 dB); at −30 dBV tp67 reads "weakens ..." (+0.2112 dB) and tp66 "supports ..." (+0.2508 dB). All four are near the boundary.
    - No row reads "departs below the card". Each tp66 row includes the Qn09 base-current omission (R3).
    - The anode-bias drop the model omits is printed beside each row, unscored. Its increment (driven drop minus zero-signal drop) in band 2 is +2.5505, +2.9874 and +4.3880 mV, with gain effects +0.0000, +0.1677 (near the boundary) and +0.1107 dB.
  - **(R3) Model omissions, sized by the card.** No readings: each gain effect is stated beside the 0.25 dB screen as a size, not a verdict. In band 2 at −45 / −40 / −30 dBV:
    - Qn09's base current (the card's tp66/tp67 0.997661, 0.997669 and 0.997692): +0.0000, +0.0609 and +0.0398 dB;
    - the follower's Vbe rising with current (tp65/tp66 0.976179, 0.976791 and 0.978506): +0.0448, +0.6031 and +0.3713 dB (the last near the boundary);
    - the control-line leak (line/tp65 0.983318, 0.983453 and 0.983601, beside detector.md's predicted 0.983): +0.0000, +0.4307 and +0.2831 dB (the last near the boundary).

    Outside band 2 every omission's gain effect is +0.0000 dB. The integrator replay, fed the card's follower trace, is stable under both diode laws, and Qn09 is cut off in 0 of 128000 samples. Its line's mean is not scored, because it is the control-line leak. In band 2 at −40 dBV its ripple is 0.0677 mV peak-to-peak (pwl) and 0.0684 mV (exponential), with a 2 kHz component of 0.0322 and 0.0325 mV. The card's control ripple there is 9.4555 mV peak-to-peak, 4.7242 mV at 1 kHz and 0.0457 mV at 2 kHz. The report notes (operator, 2026-12-14) that the card's control ripple is almost all at 1 kHz, which a full-wave rectifier through an RC integrator cannot produce, so it arrives by another path.
  - **(C) The closed loop.** Only the rectifier efficiency (tp67's rise over the drive's AC RMS) reads. The rises, the Thevenin mix and the running gain are reported, not read. The three transfer ratios that are 1 in the model by construction give no reading: each is R3's omission, sized there. In band 2 at −45 / −40 / −30 dBV, beside the card's efficiency of 0.925971, 0.948176 and 0.996370:
    - block-model and gain-corrected: "supports rectifier efficiency, under this variant, as a source of the excess" at every level (gain effects +5.8365, +4.8132 and +2.7545 dB; +5.8193, +4.7979 and +2.7417 dB);
    - exponential-rectifier and exponential-all: not discriminating at −45 dBV; "supports ..." at −40 and −30 dBV (+0.3104 and +0.2670 dB; +0.3113 and +0.2676 dB), near the boundary;
    - gain-corrected-exponential-rectifier and gain-corrected-exponential-all: not discriminating at −45 dBV; "weakens rectifier efficiency, under this variant, as a source of the excess" at −40 and −30 dBV (+0.1885 and +0.1747 dB; +0.1893 and +0.1753 dB), near the boundary.

    No row reads "departs below the card". No variant is adopted and nothing is tuned from these outcomes. What follows for A1 is the operator's call.
- **Since compared (detector elements).** The four elements the detector-stages comparison sized from the card are now in the research model, as six new detector variants, one per existing variant, each with its base's diode laws. The plan is [`2026-12-14-a-type-encoder-detector-elements.md`](../../superpowers/plans/2026-12-14-a-type-encoder-detector-elements.md). The elements are:
  - the control-line leak;
  - Qn09 on the BC169 stand-in's law, with its base current and the stand-in's recombination term (decision 2(b));
  - the two-anode rectifier with its bias path.

  Each solves its own rest and maps it onto baselineControlV, and the elements act on departures from that rest. As decision 4(a) requires, each counterpart's difference from its base includes the rest placement as well as the elements (in band 2, Qn09's solved rest current is 19.0339 µA under pwl and 25.0499 µA under exponential-rectifier (25.0501 µA under exponential-all), against the 22.6316 µA the base variants imply). The C3 sensitivity, the control-voltage comparison and the detector-stages comparison were rerun under all twelve variants, at model fingerprint 077f13213db8e0f0 ([`plausibility.md`](plausibility.md), "Detector elements against the card"). The six existing variants' figures are unchanged. The rules are those above, unchanged. The plan's approved decisions 4(b), 8-11 and 17, quoted in the detector-stages report, set where a row now reads. They are screening thresholds; a reading supports or weakens a hypothesis, and does not find a cause.
  - **C3 and C6** ([`data/detector-sensitivity-report.txt`](data/detector-sensitivity-report.txt); not scored). Against its base, each counterpart's stock mean error moves toward zero at every level, by +0.112 to +0.334 dB, and stays negative.
    - Under gain-corrected-exponential-rectifier-with-elements it is −0.318, −0.479, −0.469 and −0.391 dB at −45, −40, −35 and −30 dBV, against −0.431, −0.742, −0.677 and −0.538 dB for its base.
    - 73 of 568 stock cells fail, and 2 of 497 within the band limit (30 for the base). Gain-corrected-exponential-all-with-elements gives the same counts.
    - C6 at 48 kHz has 5 and 6 of 18 judged cells within ±10% under those two, against 3 and 7 for their bases. C6 fails under every variant.
  - **Control voltage** ([`data/control-voltage-comparison.txt`](data/control-voltage-comparison.txt)).
    - (ii) agrees in 1, 3, 8, 12, 8 and 12 of 12 eligible cells under block-model-, gain-corrected-, exponential-rectifier-, gain-corrected-exponential-rectifier-, exponential-all- and gain-corrected-exponential-all-with-elements. Their bases give 0, 2, 8, 9, 8 and 9.
    - Every difference is still positive. Band 2's gain effect under gain-corrected-exponential-rectifier-with-elements is +0.1282, +0.2913 and +0.2573 dB at −45, −40 and −30 dBV (base +0.4738, +0.6255 and +0.5747 dB). Band 3 now agrees under it (ratio 1.0785, 1.0643 and 1.0485).
    - Under the two gain-corrected exponential counterparts, every cell outside the three (iii) cells reads "no reading applies". "Supports the detector, under this variant, as a cause of A1" applies in none of them. Under the other four counterparts it still applies in band 3 at every level, among other cells. No cell reads "weakens" or "unresolved".
  - **Detector stages** ([`data/detector-stages-comparison.txt`](data/detector-stages-comparison.txt)). In R2 under the configurations, R3 under the elements and (C), every discriminating row is in band 2.
    - R2 under the three rectifier configurations and two forms (decision 8) reads "supports the rectifier stage as modelled, under this law, as a source of the excess" under the PWL law in every configuration and form (tp67 +4.4815 to +4.8749 dB at −40 dBV). Under each exponential law, every newly counted row reads "weakens ..." (tp67 −0.0012 to +0.1568 dB at −40 dBV). Duplicate rows are counted once (decision 17).
    - R3 under the elements (decision 10; −40 dBV in band 2, the one band-2 cell the trace seam does not exclude; the seam excludes bands 1 and 4 at every level, and band 3 is eligible but not discriminating, eligible 8 of 24 rows per law) reads "weakens the follower and integrator as modelled with the elements, under this law, as a source of the excess" under every law: tp65 −0.1422, +0.0067 and +0.0067 dB, and the line −0.1571, −0.0081 and +0.0060 dB, under pwl, exponential-rectifier and exponential-all.
    - In (C), the rectifier efficiency reads "weakens rectifier efficiency, under this variant, as a source of the excess" at −40 and −30 dBV under every exponential counterpart, including exponential-rectifier- and exponential-all-with-elements, whose bases read "supports ...". Under the two PWL counterparts it still reads "supports ..." (+4.4155 and +4.3974 dB at −40 dBV). Every ratio row (tp66/tp67, tp65/tp66, line/tp65) under every counterpart reads "weakens <ratio>, under this variant, as a source of the excess" (decision 9). No row reads "departs below the card".
  - **Band 2's excess, as the reports give it.** No approved rule defines whether the excess "closes", so the approved (ii) reading and the (C) 0.25 dB screen are given side by side; each counterpart's difference from its base includes the rest placement. By (ii) of the control-voltage comparison (decision 3), band 2 agrees at every level under both gain-corrected exponential counterparts (12 of 12 eligible cells overall under each), as under their bases. In (C) the line rise's gain effect in band 2 falls under every counterpart. Under the two gain-corrected exponential counterparts it is +0.1282 to +0.2950 dB, against +0.4738 to +0.6259 dB for their bases. It stays positive in every cell. That row is reported, not read. Beside the 0.25 dB stage screen, the report marks it as agreeing at −45 dBV and not agreeing at −40 and −30 dBV, each near the boundary. No reading finds a cause.

  No variant is adopted and nothing is tuned from these outcomes. What follows for A1, and whether any variant is taken further, is the operator's call.
- **Operator decision (2026-12-16).** A residual of a few tenths of a dB in band 2 is close enough. gain-corrected-exponential-all-with-elements is adopted as the working model for the encoder. It was chosen over gain-corrected-exponential-rectifier-with-elements, which matches the card equally well, as the more faithful circuit. What adoption changes in the code, and what is checked against the card, is left to a design note for the operator's approval. Still open under this model: C3's stock mean error stays negative, with 73 of 568 stock cells failing, and C6 fails ([`plausibility.md`](plausibility.md), "Detector elements against the card"). The omissions that remain (Qn09's collector side, Cn06's return) and R3's single readable cell are known limits.
- **Since scored (C++ lab, 2026-12-16).** The adopted model scored against C1-C6 by the C++ lab ([`data/adopted-model-scores.txt`](data/adopted-model-scores.txt); [`plausibility.md`](plausibility.md), "The adopted model's scores (C++ lab)"), beside the TypeScript figures above, which stay. C3 and C4 use the band-limited level, with the Catmull-Rom figure printed beside each cell, and P9 applies.
  - C3: no stock cell within the band limit fails (the TypeScript sensitivity run: 2 of 497). The worst stock cell is stock 15000 Hz −38 dBV, above the band limit: −1.739 dB band-limited, −2.868 dB by the Catmull-Rom figure (the sensitivity run's worst, −2.868 dB).
  - C4: 0 of 280 cells within the band limit fail (280 of 280 within tolerance; 30 above it reported, not judged). C4 had not been run under any detector variant.
  - C2: 8 cells fail on relDeg and on argNOverDDeg (39 of 47): studio trick 251.8-632.5 Hz (relDeg −4.989 to −2.401 deg against ±2), stock 12619.1 Hz (+5.464 deg against ±3), and studio trick 10023.7 Hz (+3.503 deg) and 12619.1 Hz (+7.711 deg) against ±2.
  - C6: 6 of 18 judged cells within ±10% at 48 kHz (the sensitivity run: 6 of 18), and 7 of 18 at 64 samples per cycle.
- **Source.** Task 9 (plausibility.md, "What this means").

### A2. The detector amplifier's finite gain: ideal or corrected

- **Question.** Qn07's open-loop gain is finite. The nodal solution falls short of the ideal Derived gain of 12.97 by −0.94 to −1.01 dB over Vbe 0.6-0.7 V at BF 400, and by −0.90 to −1.44 dB over BF 100-800 ([`detector.md`](detector.md), "Corrections not in the record"; Estimated). The block model uses the ideal gain ([`gain-law.md`](gain-law.md), "Composition"). As a sensitivity, the −0.97 dB correction moves C3's stock mean error at −40 dBV from −2.29 to −1.75 dB, and 209 of 568 stock cells still fail: it explains part of A1, not all of it. The block model's baseline is 232 of 568, so the correction recovers 23 cells. Combined with the exponential rectifier (A3), the mean error at −40 dBV is −0.742 dB and 101 of 568 stock cells fail; that combination still leaves a gap (A1).
- **Blocks.** The detector lab's amplifier gain; A1.
- **Would close it.** Qn07's operating point from audio-circuits (its collector voltage and current in the card model), or the A1 control-voltage readings, which would bear on whether the detector's scale is short (see the request's Expectations in [`control-voltage-request.md`](control-voltage-request.md)). The BC169 model is a stand-in (audio-circuits `devices.md`).
- **Since compared.** The control-voltage comparison (A1, "Since compared"; [`data/control-voltage-comparison.txt`](data/control-voltage-comparison.txt)) sets the model's rise beside the card's, under screening thresholds. (ii) agrees in 0 of 12 eligible cells for block-model and 2 of 12 for gain-corrected (band 2 at −45 and −40 dBV, both near the boundary). With the exponential rectifier (A3) it agrees in 8 of 12 without the correction and 9 of 12 with it, and the same with every detector diode exponential. In every cell of every variant the model's rise is larger than the card's (every difference is positive). Band 2's gain effect (positive: the model loses gain relative to the card) is +2.8430, +2.7774 and +2.3354 dB at −45, −40 and −30 dBV under block-model, +2.0531, +2.0160 and +1.6057 dB under gain-corrected, and +0.4738, +0.6255 and +0.5747 dB under gain-corrected-exponential-rectifier. Outside band 2 every gain effect is +0.0000 dB, because the gain law is flat below a control-voltage knee. The readings are listed under A1. No variant is adopted.
- **Since compared (detector stages).** R1 of the detector-stages comparison (A1, "Since compared (detector stages)"; [`data/detector-stages-comparison.txt`](data/detector-stages-comparison.txt)) sets the card's amplifier gain beside the model's. Both are taken against the Thevenin mix w_in·x + w_out·y that the model's gain is defined from; the card's is computed from its traces, over 20 cycles. In every band and level, from both splitter outputs, the card's gain agrees with the corrected gain (21.2886 dB) within ±0.25 dB and not with the ideal (22.2586 dB). The corrected gain is +0.1621 to +0.1963 dB above the card's, each near the boundary, and the ideal +1.1321 to +1.1663 dB. The reading is "the card's gain agrees with the corrected".
  - The fixture's own ampGainEmitterDb (45.4584 to 45.5243 dB) is taken against Cn07's + plate, a node near Qn07's virtual ground, not against the Thevenin mix. It is a different quantity, reported unscored.
  - In the closed loop the running gain is the variant's gain by definition (drive = gain·mix), so it repeats R1 and is reported, not read. It agrees in 24 of 24 rows under each gain-corrected variant and in 0 of 24 under each of the other three.
  - **Qn07's operating point** (decision 8(a) of the plan; unscored), the same in every band: the card's collector at 4.4370 V and 1.0009 mA; the model's (`amplifierOperatingPoint`, Estimated Vbe 0.65 V, base current neglected) at 4.3779 V and 1.0234 mA. Model minus card is −59.0375 mV (−1.33 %) and +22.54 µA (+2.25 %).

  No variant is adopted.
- **Since compared (detector elements).** The detector elements (A1, "Since compared (detector elements)") leave the amplifier as it was. R1 is unchanged, and the card's gain still agrees with the corrected gain. Across the counterparts, the gain correction moves the outcomes as it moved their bases:
  - (ii) of the control-voltage comparison agrees in 1 of 12 eligible cells under block-model-with-elements and 3 under gain-corrected-with-elements;
  - with the exponential rectifier as well, it agrees in 8 without the correction and 12 with it (exponential-rectifier-with-elements and gain-corrected-exponential-rectifier-with-elements);
  - stock C3 cells failing within the band limit go from 149 to 111 of 497 (block-model-with-elements to gain-corrected-with-elements), and from 80 to 2 (exponential-rectifier-with-elements to gain-corrected-exponential-rectifier-with-elements).

  In the closed loop the running gain is reported, not read. It agrees in 24 of 24 rows under each gain-corrected counterpart and in 0 of 24 under the other three, as under their bases. No variant is adopted.
- **Source.** Task 4 carry (a).

### A3. The offset between the rectifier's rest and the control voltage

- **Question.** The control line's DC level is set by the rectifier's rest point, Qn09's Vbe and the diode thresholds, all Estimated ([`detector.md`](detector.md), "Absolute control-voltage offset"). The block model does not derive it: it maps the detector's rise above rest onto the sweep's baseline, Vc = Vc0 + (c − c_rest), with Vc0 Simulated ([`gain-law.md`](gain-law.md), "Composition"). That mapping assumes the sweep's .op condition, with the integrator charge held, is the running card's zero-signal state. It is a candidate for the A1 offset.
- **The rest point's diodes are not at their tangent.** The rectifier's PWL tangent is set at 0.1 mA, but the rest current through Rn35 is sub-µA: 0.686 µA in bands 1-2 and 1.306 µA in bands 3-4, from the 1N914 junction law solved self-consistently (Task 4 review, Minor 3).
  - The exponential rest cathode is 3.584 V (bands 1-2) and 3.553 V (bands 3-4), against the PWL 3.353 and 3.352 V ([`detector.md`](detector.md), "Rectifier").
  - The mapping cancels the absolute rest, so what matters is the knee: at low drive the rectifier output rises less steeply than the PWL tangent predicts.
  - As a sensitivity (not scored, not adopted), the exponential rectifier moves C3's stock mean error at −40 dBV from −2.29 to −1.37 dB, and 190 of 568 stock cells fail against 232 ([`plausibility.md`](plausibility.md)). It accounts for part of A1. With the amplifier-gain correction (A2) as well, the mean error is −0.742 dB and 101 of 568 fail; a gap remains (A1).
  - The model's control voltages at stock, 1 kHz, −45, −40 and −30 dBV are now in [`data/detector-sensitivity-report.txt`](data/detector-sensitivity-report.txt) for every variant, ready to compare with V(control) from audio-circuits. So are the exponential rest points above.
- **Blocks.** The absolute onset of compression in the detector lab; A1.
- **Would close it.** V(control) at zero signal and at the A1 cells in the running card model, against the sweep's baseline Vc0 (2.98098 V in bands 1-2, 2.954 V in bands 3-4). Requested in [`control-voltage-request.md`](control-voltage-request.md).
- **Since compared.** Comparison (i) sets the gain law's baselineControlV beside the card's zero-signal mean, from the vendored fixture ([`data/control-voltage-comparison.txt`](data/control-voltage-comparison.txt); [`VENDORED.md`](../../../tests/fixtures/a-type-encoder/control-voltage/VENDORED.md)). The model's rest is mapped onto baselineControlV by construction, and baselineControlV is the card's own unforced operating point (the first row of the card's gain-stage sweep). So (i) compares two card results, the sweep's held .op and the zero-signal transient mean: it tests A3's assumption, that the sweep's held operating point is the running card's zero-signal state, card against card, and says nothing about the model's detector rest. The two differ by +0.0000 mV in all four bands (the vendored control-voltage.md prints the zero-signal mean minus the unforced .op as -7.34e-12, -1.37e-10, -7.24e-11 and -6.24e-11 V in bands 1 to 4 (its sign: zero-signal minus .op, the reverse of (i)'s)), so (i) agrees, under the 1 mV screening threshold (the circuit's own settling scale, not an error bound), and the reading "weakens A3's mapping assumption" does not apply. (i) is the same for every variant. On the rectifier's knee, (ii) agrees in 8 of 12 eligible cells with the exponential rectifier and 9 of 12 with the gain correction (A2) as well, against 0 of 12 for block-model; band 3 does not agree under any variant (A1, "Since compared"). No variant is adopted.
- **Since compared (detector stages).** The detector-stages comparison (A1, "Since compared (detector stages)"; [`data/detector-stages-comparison.txt`](data/detector-stages-comparison.txt)) reads the rectifier stage as modelled in open-loop replay (R2), driven by the card's own splitter outputs, and the rectifier efficiency in the closed loop (C). Of these rows, only band 2's are discriminating.
  - **The rectifier stage as modelled (R2; law, with Cn08/Cn09 and Rn33/Rn34 omitted).** Under the PWL law, R2 supports the rectifier stage as modelled, under this law, as a source of the excess at every level (tp67 gain effect +5.9359, +4.8749 and +2.7650 dB at −45 / −40 / −30 dBV). Under the exponential rectifier it is not discriminating at −45 dBV, supports at −40 dBV (+0.2975 dB) and weakens at −30 dBV (+0.2105 dB), near the boundary; with the exponential pre-integrator pair as well, the tp67 readings are the same (+0.2986 and +0.2112 dB). The tp66 rows are listed under A1. No row reads "departs below the card".
  - **The closed loop (C).** The rectifier efficiency reads "weakens rectifier efficiency, under this variant, as a source of the excess" at −40 and −30 dBV under gain-corrected-exponential-rectifier (+0.1885 and +0.1747 dB) and gain-corrected-exponential-all (+0.1893 and +0.1753 dB), near the boundary, and "supports ..." at those levels under the other four variants.
  - **The rest point's omissions (R3; sizes, not readings).** The model folds Qn09's Vbe into its rest point and draws no base current. Sized by the card in band 2 at −45 / −40 / −30 dBV, the follower's Vbe rising with current is +0.0448, +0.6031 and +0.3713 dB, and Qn09's base current +0.0000, +0.0609 and +0.0398 dB, beside the 0.25 dB screen.
  - **The anode bias resistors.** The model omits Cn08/Cn09 and Rn33/Rn34. The DC drop they would carry is printed beside each R2 row, unscored: 2.7234 mV at zero signal in bands 1-2 and 4.7778 mV in bands 3-4. The zero-signal drop cancels in every rise, so the gain effect carries the increment; in band 2 that is +0.0000, +0.1677 (near the boundary) and +0.1107 dB.

  No variant is adopted.
- **Since compared (detector elements).** The elements variants (A1, "Since compared (detector elements)"; [`plausibility.md`](plausibility.md), "Detector elements against the card") solve the detector's own rest, with no rest quantity taken from the card, and map it onto baselineControlV. So the absolute offset stays out of these readings, as the design sets (its §2).
  - **The rest (decision 11; a diagnostic, no reading).** In band 2 the solved line rest is 2.767413 V (pwl) and 2.976306 V (exponential-rectifier), beside the card's zero-signal control mean of 2.980979 V. Qn09's rest current is 19.0339 and 25.0499 µA, beside the 22.6316 µA the base variants imply. d₀ (tp65 − line) is 48.1508 and 51.7854 mV, beside the card's tp65 − line of 51.3588 mV.
  - **The rest placement against the elements.** The rest-only controls (decision 4(b)) place the base's eb by the solved rest. In (C) their step from the base is +0.0000 mV in every band 2 line rise. The report states that this is by construction (eb enters only the cut-off check, and Qn09 never cuts off), not a finding. By decision 4(b)'s labels the whole base-to-counterpart difference falls in the rest-only-to-counterpart step (−5.8604 to −9.9685 mV in the line rise at band 2, −40 dBV). But the control cannot respond to the rest placement, so it does not separate the two: as decision 4(a) requires, each counterpart's difference from its base includes the rest placement (Qn09 at 19.0339 and 25.0499 µA against the implied 22.6316 µA).
  - **The anode bias resistors, now modelled.** The tested anode-bias increment (configuration 3's tp67 rise less configuration 2's; unscored) in band 2 at −40 dBV is −3.1479 mV isolated and −3.2856 mV loaded under pwl, and −2.5604 and −2.7171 mV under exponential-rectifier. The parent's card-side estimate, as the tp67 rise change it predicts, is −2.9874 mV.
  - **R2 under the configurations, and (C).** Under the exponential laws, every newly counted R2 row reads "weakens the rectifier stage as modelled, under this law, as a source of the excess". In (C), the rectifier efficiency reads "weakens rectifier efficiency, under this variant, as a source of the excess" at −40 and −30 dBV under every exponential counterpart (+0.0447 to +0.1632 dB). Under the PWL law and the PWL counterparts both read "supports ...".
  - **Qn09's Vbe and the leak (R3 under the elements).** Every discriminating row reads "weakens the follower and integrator as modelled with the elements, under this law, as a source of the excess". The report states that R3 does not test the base-current omission, which is read through R2-loaded and (C).

  No variant is adopted.
- **Source.** Task 4 carry (b).

### A4. The fast attack's sensitivity to the integrator diodes

- **Question.** The fast attack depends on the PWL diodes' reference current, which is Estimated. Over 0.1, 1 and 10 mA, band 1's attack is 2.548, 0.531 and 0.313 ms, and band 3's 1.232, 0.315 and 0.216 ms ([`detector.md`](detector.md), "Attack and release per band"). Dn07 is the SFD108, a germanium stand-in on which audio-circuits allows no detector-threshold claim (audio-circuits `devices.md`, "SFD108"; U31, "SFD108: modelled").
- **Blocks.** The detector lab's attack; C6's steps away.
- **Would close it.** C6 agreement once A1 is settled, which is the test the write-up set for these diodes; or exponential diode models in place of the PWL tangents (the hybrid's detector). A Documented or measured SFD108 characteristic would replace the stand-in (audio-circuits U31).
- **Since run.** Exponential diode models were run as a sensitivity (not adopted): C6 at 48 kHz is at best 7 of 18 within ±10% (gain-corrected-exponential-all), so it does not close the question, with Dn07 on the SFD108 stand-in ([`plausibility.md`](plausibility.md), "Sensitivities").
- **Source.** Task 4 carry (c).

### A5. The C6 timing failure

- **Question.** C6 passes 2 of 18 cells at both render rates. On steps away the model starts sooner (t10 −40 to −79%) and finishes later at 20 dB (t90 +57 to +165%); on steps back it is slower throughout (+45 to +129%). The worst is +164.6% (studio trick, 5 kHz, up20/away t90, +38.3 cycles) ([`plausibility.md`](plausibility.md), "C6: detector timing"). The 48 kHz and 64-samples-per-cycle renders agree within a few percent, so it is not a sampling effect. The C3 onset offset (A1) feeds into it, and the data cannot separate the two.
- **Blocks.** C6 agreement; the detector lab's attack and release; the §9.7 timing target.
- **Would close it.** A rerun of C6 once A1 is localised and fixed. If C6 still fails then, the pre-integrator and integrator networks (A4) are the next suspects.
- **Since run.** Exponential detector diodes were run as a sensitivity (not adopted): C6 at 48 kHz is at best 7 of 18 within ±10% (gain-corrected-exponential-all), so it does not close the question, with Dn07 on the SFD108 stand-in ([`plausibility.md`](plausibility.md), "Sensitivities").
- **Source.** Task 9.

### A6. The detector chain's bilinear error near Nyquist

- **Question.** The detector chain is discretised by the trapezoidal rule. In the fast-attack state the bilinear transform puts a zero at Nyquist where the continuous chain still passes signal. In DC-referenced terms, at T0 = 100 (band 3, fast attack, 44.1 kHz) the error is e = 0.963 of the DC control level, 28.7 dB ([`detector.md`](detector.md), "The bound"). At the fitted law's largest T0 (3.65-9.95), the fast-attack total is 0.67-3.52 dB at 48 kHz and 0.73-3.86 dB at 44.1 kHz; the slow state is at most 0.0064 dB ([`gain-law.md`](gain-law.md), "Loop transmission at the fitted law"). The block model's chain is realised the same way, so it carries this error.
- **Blocks.** The detector lab's chain realisation at 44.1 and 48 kHz.
- **Would close it.** A chain realisation that keeps the high-frequency gain (as the band filters do), with the bound recomputed at the fitted T0; or oversampling of the control path (A18).
- **Source.** Task 4 carry (d) and the Task 4 carry on the 28.7 dB figure.

### A7. What the loop bound at G0 and the fitted law does not cover

- **Question.** The loop bound was evaluated at the fitted law: T0 peaks near the onset at 9.95 (band 1), 3.65 (band 2), 9.18 (band 3) and 9.71 (band 4), inside the 0-100 Task 4 tabulated, and the instantaneous solve's own error stays below 1e-9 dB ([`gain-law.md`](gain-law.md), "Loop transmission"). The bound is a small-signal bound per state. It does not cover the switching between the slow and fast-attack states, or the rectifier's aliasing of high-frequency ripple ([`detector.md`](detector.md), "Limits of the bound"). In the non-linear model the loop solve takes up to 16 iterations in a sample at 9.5 dBV ([`plausibility.md`](plausibility.md), "Loop solve").
- **Blocks.** A stated error bound for the detector lab under large signals.
- **Would close it.** A measured bound on the switching and aliasing terms in the Milestone 2 detector lab, for example the per-sample solve against an oversampled reference run of the same model.
- **Source.** Task 4 carry (e).

## The gain stage and limiter

### A8. Where the limiter and the gain law overlap

- **Question.** The sweep reaches the limiter's knee: the knee's Thevenin drive is 0.4054 V, and −10 dBV at the stimulus node is 0.447 V peak ([`block-model.md`](block-model.md), "The limiter"). The fit leaves out every point with a limiter flag (136 limiterActive, 20 limiterAbsoluteActive) and fits the rest through the static clipper ([`gain-law.md`](gain-law.md), "How the sweep is used"). So the law is not tested where the limiter acts, and the clipper there is Estimated: a 1N914 stand-in, VT at 300.15 K, Qn05's base current neglected, and no DC offset, while the card model puts the limiter node at 15.7 mV, moving 0.145 V with the leakage additions (audio-circuits U33).
- **Blocks.** The gain lab's limiter above the knee; the top levels of C3 (to +9.5 dBV).
- **Would close it.** A sweep of the limiter node at the flagged levels from audio-circuits, compared with the clipper; and closure of audio-circuits U33 for the limiter node's DC.
- **Source.** Task 6 carry ("the sweep may reach the limiter knee").

### A9. Compression below the limiter flag

- **Question.** The sweep compresses before its limiter flag is set, by 0.07-0.08 dB at −35 dBV at the baseline (the sweep's acceptance report, vendored as `tests/fixtures/a-type-encoder/gain-stage/gain-stage-sweep.md`, "Compression below the limiter flag"). The adopted fit attributes it to the clipper's soft knee and does not fold it into the law ([`gain-law.md`](gain-law.md), "Through the clipper"). That attribution is not tested apart from the FET's own level dependence (A13), which shows in the same residuals.
- **Blocks.** Whether the gain lab's limiter and law split the compression as the card does.
- **Would close it.** The limiter node and the FET stage's output read separately at −40 to −30 dBV in the sweep, so the two contributions can be told apart.
- **Source.** The sweep's approval note in the ledger (carry to Task 9).

### A10. The fitted series term Rs has no identified origin

- **Question.** The default static form misses the sweep by 0.86-1.28 dB, so the adopted form adds an effective series resistance per channel, fitted with r0 and Vp: Rs = 629.7, 270.9, 619.0 and 672.6 ohm in bands 1-4 ([`gain-law.md`](gain-law.md), "The adopted form"). The SPF321_SHUNT model has no RD or RS. Rs scales roughly with Rn08 (10K in band 2, 47K elsewhere), which suggests a loading or bootstrap effect the static divider leaves out, for example the Qn06/Cn06 gate feed with a non-zero drain DC. It is a fit, classed Estimated ([`provenance.md`](provenance.md)).
- **Blocks.** A derived gain law; any claim that the law holds outside the sweep's conditions, which the running loop may not share (A1).
- **Would close it.** audio-circuits identifies what in the card or its model makes the channel look like Rs + r0/(1 − Vgs/Vp). The FET model's parameters are themselves Estimated (audio-circuits U5, U32).
- **Source.** Task 9.

### A11. G0 sits 0.74-0.79 dB below the card values

- **Question.** The card-value make-up gain, 20·log10 |M(1 kHz)| with the Rn19 divider, is 0.782, 0.741, 0.791 and 0.779 dB above the sweep's small-signal gain in bands 1-4 ([`gain-law.md`](gain-law.md), "Results"). The law takes G0 from the sweep (Simulated). The cause is not established; it is consistent with the finite loop gain of Qn03-Qn04, Qn05's follower loss and the loading of Rn20 by Qn05's base. Rn17 is an AOT value (audio-circuits U2).
- **Blocks.** A make-up gain derived from card values rather than read from the sweep.
- **Would close it.** A derivation with the transistor models of Qn03, Qn04 and Qn05, checked against the sweep's G0.
- **Source.** Task 9.

### A12. No pin-10 to stimulus-node transfer is recorded

- **Question.** The sweep's levels are dBV at each band's stimulus node. audio-circuits records no transfer from pin 10 to those nodes, so the block model reaches them through acfx's own Task 3 filter models ([`gain-law.md`](gain-law.md), "How the sweep is used"). Those models are not checked against the card model's own pin 10 → stimulus-node transfer. The part of the path from pin 10 to tp35 includes R502, which has only a working value (audio-circuits U6), and the pin 10 → tp33 ratio runs from −0.11 to +1.47 dB over 20 Hz-20 kHz (audio-circuits U37).
- **Blocks.** Whether a level error at the stimulus node contributes to A1.
- **Would close it.** The pin 10 → stimulus-node transfer of each band from audio-circuits at the sweep's frequencies, compared with the Task 3 models.
- **Source.** The sweep's approval note in the ledger (carry to Task 9).

### A13. The FET's level dependence and the gate feed

- **Question.** In bands 1 and 3 the adopted law's mean residual drifts by about −0.1 dB from −40 to −10 dBV: the sweep's attenuation falls with level by up to 0.2 dB at high attenuation (30.38 dB at −60 dBV, 30.17 dB at −20 dBV, band 1, 4.33 V) ([`gain-law.md`](gain-law.md), "Reading the residuals"). The static law has no level term. The Qn06/Cn06 gate feed, which linearises the FETs at large signal, is left out of the law.
- **Blocks.** The gain lab's large-signal behaviour beyond 0.2 dB accuracy.
- **Would close it.** A law with a level term or the gate feed modelled (the hybrid's FET stage), checked against the sweep's level series.
- **Source.** Task 9.

## Filters and summation

### A14. Q281's base impedance in band 2

- **Question.** Q281's base input impedance, about β·(R282 + re), lies in parallel with R284 ∥ R285 and raises the C281 coupling corner. The BC168's gain grade is not printed, so β is unknown, and the model leaves it out. As an Estimated sensitivity, β = 100 moves band 2 by −0.19 dB at 20 Hz and β = 400 by −0.05 dB ([`filters.md`](filters.md), "Assumptions specific to band 2"). Band 2 is the near-null difference 1 − 1.0327·H_1 there, which is why a small term matters. The C1 check found the worst direct-path error at 20 Hz to be 0.155 dB, within tolerance ([`plausibility.md`](plausibility.md), "Carry items checked here").
- **Blocks.** Band 2's response below about 50 Hz to better than 0.2 dB.
- **Would close it.** Q281's operating point and β from audio-circuits (its BC168 stand-in; pin J's source impedance is audio-circuits U18). Then the term goes into the model.
- **Source.** Task 3 carry.

### A15. Band 2's subtraction weight is 1.0327, not 1

- **Question.** With ideal transistors, the band 2 subtraction weights are w1 = w3 = 1.03271, leaving a floor of 1 − w = −0.0327 (−29.7 dB, inverted) above band 3 and below band 1 ([`filters.md`](filters.md), "Open question: band 2's subtraction weight"). An emitter resistance of about 35 ohm in Q281 (about 0.74 mA of collector current) would make the weight exactly 1. Whether that is the designers' intent, and what Q281's operating point gives, is not derived. C1 passes (worst 0.357 dB), so the floor is not visible at C1's tolerance.
- **Blocks.** Band 2's stop-band floor in the filters lab.
- **Would close it.** Q281's operating point from audio-circuits (with A14); the band 2 derivation's reading (audio-circuits U20).
- **Source.** filters.md.

### A16. The common-line load's phase, and the C2 studio-trick failure

- **Question.** G_L = 51.391 µS is fitted to the magnitude of one Simulated run with all four bands on; its phase is unchecked ([`block-model.md`](block-model.md), "The correction sum"). C2 stock passes, but the studio trick fails from 251.8 to 796.2 Hz, +5.0° at 251.8 Hz shrinking to 2.1° at 796.2 Hz, in both relDeg and argNOverDDeg with opposite signs ([`plausibility.md`](plausibility.md), "C2: studio trick"). The error lies in the band-side signal, which has the right size (within 0.06 dB) and the wrong phase. The data cannot separate the band 3/4 filter phase in their stop bands from the line network's phase with only bands 3 and 4 loading it. The second is the more likely, as a judgement.
- **Blocks.** C2 agreement for the studio trick; the summation lab's line model; the studio-trick rise (audio-circuits U11, U16).
- **Would close it.** The phase of the common line against the Simulated full node with bands 3 and 4 only, from audio-circuits; then G_L refitted, or the line built from parts, and C2 rerun.
- **Source.** Task 6 carry ("G_L phase checked by C2").

### A17. The addition stage leaves out the transistor capacitances

- **Question.** The addition stage's transfer (pin 8 / common line, 0.97275 at the refit card's operating point) neglects transistor capacitances, Early effect and D531/D532 conductance ([`block-model.md`](block-model.md), "The addition stage"). So agreement at 20 kHz is shown only by C1 stock at 20 kHz (+0.22 dB). The refit-card figure has no direct Simulated check; the original-fit figure matches its Simulated routing within 0.004 dB. The record weight w_rec = 1.37461 is 0.44% above the Simulated 1.36854 (0.04 dB), not separable in C1 or C3. The addition stage's bias rests on the BC414B stand-in, whose tp60 reading audio-circuits leaves open (U34).
- **Blocks.** The summation lab near 20 kHz and at large signal (the D531/D532 clipper).
- **Would close it.** A Simulated pin 8 / line transfer at the refit card from audio-circuits over 20 Hz-20 kHz; closure of audio-circuits U34.
- **Source.** Task 6 carry.

## Rates, product states and harness

### A18. Above the band limit at 44.1 and 48 kHz

- **Question.** At 44.1 and 48 kHz no stable causal zero-latency filter meets the filter budget to 20 kHz; each block meets its 0.1 dB / 1 deg share only up to 11.6-17.9 kHz ([`filters.md`](filters.md), "Results"). Oversampling 2x gives the full band within the share, at a resampler round trip of about 54 samples (1.22 ms) at 44.1 kHz or 31 samples (0.64 ms) at 48 kHz for 80 dB, or a minimum-phase resampler's in-band phase error, not computed ([`data/oversampling-latency.txt`](data/oversampling-latency.txt)). The design record keeps zero latency until the operator decides.
- **Blocks.** C1-C5 cells above the band limit at 44.1/48 kHz (reported, not judged, P9, decided 2026-12-12); A6.
- **Would close it.** The operator decided (2026-12-12) zero latency at every rate (P7) and reported-not-judged for the cells above the limit (P9). The limit itself stands; P7 is taken up again once C2-C4 and C6 agree ([`README.md`](README.md), "P7: oversampling").
- **Source.** Task 3; operator decision of 2026-12-11 (taken up at Task 10).

### A19. Direct-path unity needs an acfx state the card does not have

- **Question.** The card's direct path is not unity (+4.36 dB at 20 Hz, all bands off), so the §9.7 "within floating-point precision" target applies only to an acfx state whose direct path is the identity ([`validation-method.md`](validation-method.md), "Direct-path unity").
- **Blocks.** The §9.7 direct-path unity target.
- **Would close it.** The Milestone 2 product design decides whether that state exists (operator decision, 2026-12-11: deferred to it).
- **Source.** Task 7.

### A20. Settling flags from an acfx trace

- **Question.** C6's preSettled and settled flags decide whether a run is comparable ([`validation-method.md`](validation-method.md), "C6"). The research scripts compute them for the block model; nothing in acfx computes them from an acfx trace yet.
- **Blocks.** The Milestone 2 C6 harness.
- **Would close it.** The Milestone 2 harness implements the fixture's settling rule, with a test.
- **Source.** Task 7 carry to Milestone 2.

### A21. The U37 closing commit

- **Question.** The operator approved the U37 working relation (Dolby Level ≈ 300 mV RMS at pin 10 at 850 Hz) on 2026-12-11 ([`calibration.md`](calibration.md)). audio-circuits owns U37 and records the approval under its own rules; until it does, U37 stays open there.
- **Blocks.** Citing a closed U37 in the plugin calibration and the Milestone 4 report.
- **Would close it.** The audio-circuits commit that closes U37, cited here.
- **Source.** Task 7.

## The exact lab as a reference (real-time engine plan)

### A22. The lab's detector Newton fails on loud high-frequency inputs, inside the stress set

- **Question.** At its reference settings the exact C++ lab fails on some loud inputs (plan
  `docs/superpowers/plans/2026-12-16-a-type-encoder-real-time-engine.md`, Task 6, "Reference finding"). Should its
  settings or its residual check change, given that the lab is the engine's exact reference and stays unchanged?
  - **The runs:** the stock encoder at 48 kHz, sines from silence for 0.2 s, 0.5 dB steps; first failure by frequency:
    - 20 Hz: +16.0 dBV, notConverged (band 1);
    - 100 Hz and 1 kHz: +14.5 dBV, notConverged (band 2);
    - 5 kHz: none up to +16 dBV;
    - 10 kHz: +16.0 dBV, notConverged (band 3);
    - 15 kHz: +12.5 dBV, residualOverLimit (band 4);
    - 20 kHz: +4.5 dBV, notConverged (band 4, its detector Newton at the 200-iteration cap). This is inside the
      card's characterised range, which reaches +9.5 dBV (C3).
  - **Cause up to +9.5 dBV:** the 1e-14 V Newton step tolerance stalls on rounding at large node voltages.
    - At 1e-13 V the +4.5 and +9.5 dBV 20 kHz cases converge.
    - Turning WARM off does not help.
  - **Beyond:** residualOverLimit from +12.5 dBV (band 4, 15 and 20 kHz) persists at 1e-13 and 1e-12 V.
- **Blocks.** The lab as a reference on loud high-frequency material. The real-time engine's Task 6 works around it by
  the operator's decision there (the 1e-13 V lab where the reference-setting lab fails; the engine alone beyond).
- **Would close it.** An operator decision on the lab's Newton tolerance and its residual-check limits at large
  voltages, with the lab's bit-identity and equivalence tests re-run under it.
- **Source.** Real-time engine plan, Task 6 (2026-12-16).
