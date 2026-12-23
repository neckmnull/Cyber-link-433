# Post-quantum algorithm landscape (Dec 2026) for 32-bit FPU-less MCUs and a ~250-byte-packet radio link

Conventions used below:
- "pqm4" numbers are Cortex-M4 cycle counts from the pqm4 benchmark table. pqm4 measures on a NUCLEO-L4R5ZI clocked at **24 MHz** ("All cycle counts were obtained at 24MHz to avoid wait cycles due to the speed of the memory controller"). These are **not** RV32IMAC numbers. Memory columns are pqm4's "Memory Evaluation" bytes, which is pqm4's stack measurement. — [pqm4 README](https://github.com/mupq/pqm4), [pqm4 benchmarks.md](https://github.com/mupq/pqm4/blob/master/benchmarks.md)
- "Packets" = ceil(bytes / 250), ignoring headers and fragmentation overhead. This is my own arithmetic, meant only to show order of magnitude.
- "ms @160 MHz" = pqm4 cycles / 160e6, a lower bound for an RV32IMAC core, which lacks the M4's DSP/long-multiply-accumulate instructions and the hand-written M4 assembly (see the RISC-V section). This is an inference, not a measurement.

---

## Q1. KEMs: sizes, cycles, RAM, fitness for a slow radio link

### Takeaway
ML-KEM is the only KEM that is standardized (FIPS 203, Aug 2024), cheap on an MCU (~0.4–1.1 M cycles per operation on M4, ~5–7.5 KB stack) and moderately sized (800–1568 B public key, 768–1568 B ciphertext, i.e. 4–7 radio packets per direction). Every alternative is either larger on air (HQC, FrodoKEM, BIKE), not NIST-standardized (sntrup761, NTRU), or has a huge public key and a fresh 2026 cryptanalysis cloud (Classic McEliece). For a LoRa mesh, ML-KEM-512 or -768 is the realistic choice. Classic McEliece is the one exotic case worth noting: its ciphertext is tiny (96 B) if the 261 KB public key is pre-provisioned in flash.

### Comparison table: KEMs

| Scheme | Status (Dec 2026) | NIST cat. | pk (B) | ct (B) | ss (B) | Packets pk / ct | M4 cycles KeyGen / Encaps / Decaps (impl) | M4 stack KG/Enc/Dec (B) |
|---|---|---|---|---|---|---|---|---|
| ML-KEM-512 | FIPS 203 final | 1 | 800 | 768 | 32 | 4 / 4 | 392k / 391k / 428k (m4fspeed) | 4,372 / 5,436 / 5,412 |
| ML-KEM-768 | FIPS 203 final | 3 | 1,184 | 1,088 | 32 | 5 / 5 | 642k / 659k / 708k (m4fspeed) | 5,396 / 6,468 / 6,452 |
| ML-KEM-1024 | FIPS 203 final | 5 | 1,568 | 1,568 | 32 | 7 / 7 | 1.02M / 1.03M / 1.09M (m4fspeed) | 6,436 / 7,500 / 7,484 |
| HQC-1 (spec v5.x, 2025) | Selected 11 Mar 2025; FIPS 207 draft planned, final expected 2027 | 1 | 2,241 | 4,433 | 32 | 9 / 18 | 52.7M / 105.7M / 159.6M (hqc-128 clean; pqm4 build may be older spec version) | 33,644 / 51,428 / 55,892 |
| HQC-3 / HQC-5 | same | 3 / 5 | 4,514 / 7,237 | 8,978 / 14,421 | 32 | 19/36, 29/58 | n/a | n/a |
| BIKE-L1 | Not selected (Round 4 ended) | 1 | 1,541 | 1,573 | 32 | 7 / 7 | 27.4M / 3.36M / 56.7M (m4f) | 43,976 / 32,192 / 91,372 |
| FrodoKEM-640 | Not NIST; recommended by BSI/ANSSI as conservative option; ISO track | 1 | 9,616 | 9,752 | 16 | 39 / 40 | not in current pqm4 table | n/a |
| FrodoKEM-976 / -1344 | same | 3 / 5 | 15,632 / 21,520 | 15,792 / 21,696 | 24 / 32 | 63/64, 87/87 | n/a | n/a |
| Classic McEliece 348864 | Not NIST-standardized; BSI advised against new use (1 Oct 2026) | 1 (claimed) | 261,120 | 96 | 32 | 1045 / **1** | not in pqm4 table (pk doesn't fit typical M4 RAM) | n/a |
| Classic McEliece 460896 / 6688128 | same | 3 / 5 (claimed) | 524,160 / 1,044,992 | 156 / 208 | 32 | — / 1 | n/a | n/a |
| sntrup761 (NTRU Prime) | Not NIST; used in OpenSSH hybrid | 2 (claimed by liboqs) | 1,158 | 1,039 | 32 | 5 / 5 | not in current pqm4 table | n/a |
| NTRU-HPS-2048-509 | Not NIST (Round 3 finalist, not selected) | 1 | 699 (unverified) | 699 (unverified) | 32 | 3 / 3 | not in current pqm4 table | n/a |

### Cited findings
- ML-KEM sizes: ek 800/1184/1568 B, ct 768/1088/1568 B, 32-byte shared secret; FIPS 203 published 13 Aug 2024. — [FIPS 203](https://nvlpubs.nist.gov/nistpubs/FIPS/NIST.FIPS.203.pdf); publication date per the [NIST PQC project page](https://csrc.nist.gov/Projects/post-quantum-cryptography/post-quantum-cryptography-standardization)
- ML-KEM, HQC-128 and BIKE-L1 cycles and stack, as tabulated above. — [pqm4 benchmarks.md](https://github.com/mupq/pqm4/blob/master/benchmarks.md)
- pqm4 only includes schemes that are FIPS 203/204/205, NIST-selected, NIST round 4, or KpqC round 2. FrodoKEM, sntrup761 and NTRU are not in the current table. — [pqm4 README](https://github.com/mupq/pqm4)
- HQC was selected on 11 Mar 2025 as a backup to ML-KEM, based on different math (codes). NIST planned a draft "in about a year", then a 90-day comment period, with the final standard in 2027. — [NIST news](https://www.nist.gov/news-events/news/2025/03/nist-selects-hqc-fifth-algorithm-post-quantum-encryption)
- NIST presented "FIPS 207: HQC-KEM" at the 6th PQC Standardization Conference (Sept 2025). — [NIST CSRC presentation](https://csrc.nist.gov/Presentations/2025/fips-207-hqc-kem)
- As of 10 Dec 2026, the NIST PQC project page still describes HQC only as "selected for standardization on March 11, 2025" (NIST IR 8545) and does not list a FIPS 207 draft. — [NIST PQC project page](https://csrc.nist.gov/Projects/post-quantum-cryptography/post-quantum-cryptography-standardization). **Whether the FIPS 207 IPD is published is unverified.**
- HQC current parameters: HQC-1 pk 2241 / ct 4433, HQC-3 4514 / 8978, HQC-5 7237 / 14421, 32-byte seed secret key. — [IETF draft HQC for COSE-HPKE (Oct 2026)](https://www.ietf.org/archive/id/draft-reddy-cose-hpke-hqc-00.html), [HQC spec 2025-08-22](https://www.pqc-hqc.org/doc/hqc_specifications_2025_08_22.pdf). The older 2023 spec has HQC-128 pk 2249 / ct 4481; liboqs still lists pk 2249 — [HQC spec 2023](https://pqc-hqc.org/doc/hqc-specification_2023-04-30.pdf), [liboqs HQC](https://openquantumsafe.org/liboqs/algorithms/kem/hqc)
- BIKE sizes: L1 pk 1541 / ct 1573 / sk 5223; L3 3083 / 3115; L5 5122 / 5154. — [liboqs BIKE](https://openquantumsafe.org/liboqs/algorithms/kem/bike)
- FrodoKEM sizes (AES and SHAKE variants identical): 640 pk 9616 / ct 9752 / ss 16; 976 15632 / 15792 / 24; 1344 21520 / 21696 / 32. — [liboqs FrodoKEM](https://openquantumsafe.org/liboqs/algorithms/kem/frodokem)
- Classic McEliece sizes: 348864 pk 261,120 / sk 6,492 / ct 96; 460896 524,160 / 13,608 / 156; 6688128 1,044,992 / 13,932 / 208. — [liboqs Classic McEliece](https://openquantumsafe.org/liboqs/algorithms/kem/classic_mceliece)
- On 1 Oct 2026, BSI advised against Classic McEliece "in new developments". The advisory followed ePrint 2026/1630 (Ghoshal, Ishai, Jain, Sun), which estimates key recovery at 2^130–2^149 bit operations against claimed levels of 2^143–2^272 (mceliece348864: 2^130.4 vs 2^143). BSI says there is "no practical attack" and says ML-KEM and FrodoKEM are unaffected and preferred. BSI plans to revise TR-02102-1 in early 2027. — [postquantum.com summary](https://postquantum.com/security-pqc/classic-mceliece-key-recovery-bsi/); BSI's own note is linked there ([BSI Notes_Classic_McEliece.pdf](https://www.bsi.bund.de/SharedDocs/Downloads/EN/BSI/Crypto/Notes_Classic_McEliece.pdf)), but I did not open the BSI PDF myself.
- sntrup761: pk 1158, sk 1763, ct 1039, ss 32, claimed NIST level 2. — [liboqs NTRU Prime](https://openquantumsafe.org/liboqs/algorithms/kem/ntruprime)
- BSI accepts ML-KEM and lists FrodoKEM and Classic McEliece as alternatives (the McEliece part predates the Oct 2026 advisory). ANSSI treats FrodoKEM as an acceptable conservative alternative but calls it "heavier and slower". — [postquantum.com on BSI](https://postquantum.com/security-pqc/germany-bsi-pqc-deadlines-2030/), [ANSSI follow-up position paper](https://cyber.gouv.fr/sites/default/files/document/follow_up_position_paper_on_post_quantum_cryptography.pdf)

### RISC-V RV32 data (sparse)
- There is no standard RV32IMAC benchmark suite comparable to pqm4. The mupq "pqriscv" project supports only the VexRiscv FPGA soft core and publishes no result table on its README. — [pqriscv](https://github.com/mupq/pqriscv)
- Zhang, Yan, Huang, Koç (TCHES 2025, ePrint 2024/1515) optimize Keccak, Kyber and Dilithium NTTs for RV32/64 IM (+B, +V) with Plantard/Montgomery arithmetic and claim speed records. Their artifact includes RV32IM targets, but I could not extract the cycle tables. — [ePrint 2024/1515](https://eprint.iacr.org/2024/1515), [artifact](https://artifacts.iacr.org/tches/2025/a4/)
- Kyber NTT on the SiFive FE310 (RV32IMAC E31 core, the same ISA class as the target): ~21,975 cycles vs 28,417 for prior work (Greconici et al.). The extracted table was garbled, so treat these as approximate. — [arXiv 2309.00440](https://arxiv.org/pdf/2309.00440)
- Custom-instruction RISC-V work (PQ.V.ALU.E) cuts Kyber/Dilithium NTT cycles by >80% vs optimized assembly. This is not applicable to a stock core. — [ePrint 2023/1505](https://eprint.iacr.org/2023/1505)

### Inferences
- **On-air cost dominates CPU cost.** ML-KEM-768 is ~0.65–0.7 M cycles per operation on M4. Even with a 2–4× penalty for portable C on RV32IMAC without the M4's UMLAL/SMLAD and assembly NTT, each operation is ~10–20 ms at 160 MHz, which is negligible next to the 5+5 radio packets (~2.3 KB both ways) at a few hundred ms airtime each. The 2–4× factor is my estimate and is unverified.
- ML-KEM-512 saves ~1 packet each way vs -768 (800/768 vs 1184/1088 B). Policy bodies push for -768 (see Q3), so -512 is a deliberate trade-off.
- Classic McEliece is the only KEM whose per-session over-air cost fits one packet (96 B ct). That only works if the 261 KB pk per recipient is pre-distributed into flash: 4 MB of flash holds ~10–12 such keys at most. Given the Oct 2026 BSI advisory, it is not a good basis for a new design.
- HQC is the standardized "diversity backup", but its ct alone is 18 packets at level 1 and it costs ~100–160 M cycles on M4. It is unattractive for LoRa.
- sntrup761 is size-equivalent to ML-KEM-768 but non-NIST. Choose it only for an OpenSSH-style ecosystem; it has no MCU advantage.
- ML-KEM keygen is ~0.4–1 M cycles, so ephemeral per-session keys (forward secrecy) are CPU-cheap. The cost that matters is the extra pk transmission.

### Gaps
- No authoritative RV32IMAC (stock, no B/V/P extensions) cycle table for full ML-KEM/HQC/BIKE was found. The ESP32-specific numbers are covered by the other researcher.
- The pqm4 clean (portable C) ML-KEM cycles were not extracted; only m4fspeed was.
- NTRU-HPS-2048-509 sizes (699/699) come from memory of the round-3 spec and were not verified this session.
- Whether the FIPS 207 (HQC) IPD has been released by Dec 2026 is unverified. The 10 Dec 2026 NIST page doesn't list it.

---

## Q2. Signatures: sizes, cycles, RAM; Falcon on FPU-less cores; on-ramp candidates

### Takeaway
ML-DSA-44 is standardized and integer-only, but its 2,420 B signature is 10 packets. Falcon-512/FN-DSA (666 B sig, 897 B pk) is the smallest *standardized-track* lattice signature, but FIPS 206 is **still "in development"** on NIST's page (10 Dec 2026). Its signing needs 53-bit floating point, which on an FPU-less RV32 means constant-time integer emulation (slow) or the newer fixed-point signers. Its verification is cheap and integer-only. Hash-based LMS/XMSS (SP 800-208) are standardized, integer-only, with tiny public keys and ~1–2.5 KB signatures, but they are stateful. The really small signatures (UOV 96–135 B, MAYO-2 ~239 B, SNOVA 272 B, SQIsign 200 B) are all Round-3 on-ramp candidates, with no standard expected before ~2028+.

### Comparison table: signatures (NIST level 1–2 unless stated)

| Scheme | Status (Dec 2026) | pk (B) | sig (B) | Packets sig | M4 cycles KeyGen / Sign / Verify (impl) | M4 stack KG/Sign/Verify (B) | FP needed? |
|---|---|---|---|---|---|---|---|
| ML-DSA-44 | FIPS 204 final | 1,312 | 2,420 | 10 | 1.43M / 3.94M / 1.42M (m4f) | 38,296 / 44,816 / 8,912 | No |
| ML-DSA-44 (low-stack) | same | 1,312 | 2,420 | 10 | 1.81M / 8.93M / 2.87M (m4fstack) | 4,400 / 5,020 / 2,584 | No |
| ML-DSA-65 | FIPS 204 final (cat. 3) | 1,952 | 3,309 | 14 | 2.52M / 6.19M / 2.42M (m4f) | 60,824 / 68,872 / 9,888 | No |
| ML-DSA-87 | FIPS 204 final (cat. 5) | 2,592 | 4,627 | 19 | 4.28M / 7.95M / 4.19M (m4f) | 97,688 / 107,892 / 12,060 | No |
| FN-DSA-512 / Falcon-512 | FIPS 206 "in development" | 897 | 666 (padded) | 3 | 67.7M / 22.5M / 0.40M (fndsa_provisional m4f) | 14,348 / 41,952 / 2,976 | **Sign: yes (53-bit)**; verify: no |
| SLH-DSA-SHAKE-128s | FIPS 205 final | 32 | 7,856 | 32 | 3.23G / 24.6G / 24.4M (clean) | 2,988 / 2,460 / 1,872 | No |
| SLH-DSA-SHAKE-128f | FIPS 205 final | 32 | 17,088 | 69 | 50.5M / 1.18G / 70.5M (clean) | 2,760 / 2,372 / 2,568 | No |
| LMS (SHA-256/256, H=10, W=8) | SP 800-208 final (stateful) | 56 (derived) | ~1,452 (derived) | 6 | not measured here | small | No |
| LMS (SHA-256/192, H=10, W=8) | SP 800-208 | 48 (derived) | ~900 (derived) | 4 | — | small | No |
| MAYO-1 | On-ramp Round 3 | 1,456 | 464 | 2 | 9.57M / 16.9M / 11.0M (m4f, earlier-round version) | 179,276 / 251,204 / 253,484 | No |
| MAYO-2 | On-ramp Round 3 | 2,928 | 239 | **1** | 9.58M / 11.0M / 6.03M (m4f, earlier-round version) | 169,548 / 168,700 / 159,500 | No |
| UOV-Is-pkc | On-ramp Round 3 | 66,576 | **96** | 1 | — | — | No |
| UOV-Ip-pkc | On-ramp Round 3 | 46,591 | 135 | 1 | ov-Ip (m4f): 139M / 2.51M / 1.0M | 18,676 / 5,192 / 2,520 | No |
| SNOVA_I_S | On-ramp Round 3 | 1,016 | 272 | 2 (just over) | — | — | No |
| SNOVA_I_K | On-ramp Round 3 | 376 | 528 | 3 | — | — | No |
| QR-UOV I (127,156,54,3) | On-ramp Round 3 | 24,256 | 200 | 1 | — | — | No |
| SQIsign I | On-ramp Round 3 | 83 | 200 | 1 | none on M4 in pqm4 (x86: 24.7 ms sign, 3.15 ms verify) | — | No (big-integer isogenies) |
| HAWK-512 | **Withdrawn** from on-ramp (2026) | 1,024 | 555 | 3 | 53.7M / 1.97M / 1.29M (ref) | 14,580 / 4,856 / 6,272 | Keygen uses FP in ref (unverified) |
| FAEST-128s / -128f | On-ramp Round 3 | 32 | 4,066 / 5,170 | 17 / 21 | — | — | No |
| MQOM L1 (shorter) | On-ramp Round 3 | 52 | 2,492 | 10 | — | — | No |
| SDitH3-L1 (short) | On-ramp Round 3 | 70 | 3,721 | 15 | — | — | No |
| CROSS / LESS | **Not advanced** to Round 3 | — | — | — | cross-r-sdp-1-fast ref: 5.6M / 217M / 143M | 5,200 / 218,304 / 105,604 | No |

### Cited findings: standards status
- FIPS 204 (ML-DSA) and FIPS 205 (SLH-DSA) were published 13 Aug 2024. As of the page update of 10 Dec 2026, Falcon "will be published in FIPS 206 (in development)". — [NIST PQC project page](https://csrc.nist.gov/Projects/post-quantum-cryptography/post-quantum-cryptography-standardization)
- The FN-DSA draft was sent for approval on 28 Aug 2025. NIST (Perlner) said the IPD was "basically written" and expected "soon". — [DigiCert](https://www.digicert.com/blog/quantum-ready-fndsa-nears-draft-approval-from-nist), [NIST presentation](https://csrc.nist.gov/csrc/media/presentations/2025/fips-206-fn-dsa-%28falcon%29/images-media/fips_206-perlner_2.1.pdf)
- May 2026 IETF LAMPS drafts still call FIPS 206 "forthcoming". — [draft-ietf-lamps-fn-dsa-certificates](https://datatracker.ietf.org/doc/html/draft-ietf-lamps-fn-dsa-certificates)
- **I could not confirm whether the FIPS 206 IPD was published in 2026**; secondary sources expected the final in "late 2026 or early 2027". — [Encryption Consulting](https://www.encryptionconsulting.com/education-center/fn-dsa-fips-206/)
- FIPS 206 design points NIST floated (Oct 2025 forum): only randomized signing, the BUFF transform, separate pure/prehash variants, public key hashed into signing, and the question "Should we add support for a fixed-point version of signing?" (commenters said yes). No FN-DSA-768 exists, because the ring dimension must be a power of two. — [pqc-forum "FIPS 206 Status Update"](https://groups.google.com/a/list.nist.gov/g/pqc-forum/c/1HXzjlMUU6Y/m/KNSPqC02BgAJ)
- On-ramp Round 3 was announced 14 May 2026 with 9 candidates: FAEST, HAWK, MAYO, MQOM, QR-UOV, SDitH, SNOVA, SQIsign, UOV. The round is expected to last ~2 years, and the 7th PQC conference is planned for late spring/early summer 2027. — [NIST news (May 2026)](https://www.nist.gov/news-events/news/2026/05/nine-candidates-advance-third-round-additional-digital-signatures-pqc), [CSRC news](https://csrc.nist.gov/News/2026/nist-advances-9-candidates-to-the-3rd-round-of-pqc)
- The HAWK team then **withdrew** HAWK ("The submission team has withdrawn HAWK from the additional digital signatures standardization process"; page updated 13 Oct 2026). — [NIST Round 3 page](https://csrc.nist.gov/projects/pqc-dig-sig/round-3-additional-signatures)
- CROSS and LESS are not in the Round 3 list. — same source

### Cited findings: sizes and performance
- On-ramp sizes and x86 timings (single Xeon 6975P-C) come from the PQShield signature zoo (updated 9 Dec 2026). Examples: MAYO-2 pk 2928 / sig 239; UOV-Is-pkc 66,576 / 96; SQIsign I 83 / 200 (24.65 ms sign, 3.15 ms verify on x86); SNOVA_I_S 1016 / 272; FAEST-128s 32 / 4066; Falcon-512 897 / 666. — [nist-sigs-zoo signatures](https://pqshield.github.io/nist-sigs-zoo/signatures/), [zoo index](https://pqshield.github.io/nist-sigs-zoo/)
- Note: the zoo's MAYO-1/MAYO-2 sizes (1456/464, 2928/239) differ from the Round-1/2 MAYO sizes (MAYO-2 pk 4912 / sig 186, from memory, unverified). Round 3 tweaks changed the parameters, so the pqm4 MAYO cycles above may be for an older parameter set.
- All M4 cycles and stack figures in the table come from [pqm4 benchmarks.md](https://github.com/mupq/pqm4/blob/master/benchmarks.md) (24 MHz NUCLEO-L4R5ZI). Its HAETAE and FN-DSA rows have wide min/max spreads (rejection sampling).
- ML-DSA sizes: pk 1312/1952/2592, sig 2420/3309/4627. — [FIPS 204](https://nvlpubs.nist.gov/nistpubs/FIPS/NIST.FIPS.204.pdf)
- SLH-DSA-128s/128f: pk 32, sig 7856/17088. — [FIPS 205](https://nvlpubs.nist.gov/nistpubs/FIPS/NIST.FIPS.205.pdf), consistent with the [zoo](https://pqshield.github.io/nist-sigs-zoo/signatures/)
- LMS/XMSS: CNSA 2.0 allows only single-tree LMS and XMSS (not HSS or XMSS^MT) for software/firmware signing. — [postquantum.com CNSA 2.0 FAQ summary](https://postquantum.com/security-pqc/nsa-cnsa-2-0-faq-v2-1-update/). LMS size figures in the table are **my derivation** from the RFC 8554 formula (sig = 4 + [4 + n + p·n] + 4 + h·n; for n=32, W=8, p=34, h=10 that gives 1452 B; for W=4, p=67, it gives 2508 B; pk = 4+4+16+n). These are not verified against a library.

### Cited findings: Falcon/FN-DSA on FPU-less cores
- Falcon's Gaussian sampling and FFT need IEEE-754 binary64 (53-bit mantissa). Cortex-M4F has only single precision, so it is "not directly usable" for signing. Cortex-M7 is the only Cortex-M core with a suitable double-precision FPU, and native-FPU Falcon on several M7 boards showed **constant-time irregularities**, making signing insecure where timing is observable. — search summary of [ePrint 2025/123](https://eprint.iacr.org/2025/123.pdf) and related ePrints (the snippets were not fully read; treat the M7 claim as moderately verified)
- Pornin's 2019 "New efficient, constant-time implementations of Falcon" includes integer-only FP emulation that is constant-time "for all values that may appear as part of Falcon". — [ePrint 2019/893](https://eprint.iacr.org/2019/893), [falcon-impl-20190802.pdf](https://falcon-sign.info/falcon-impl-20190802.pdf)
- A secondary source puts constant-time FP emulation at ~20× slower than native FP. A PQShield write-up reports a 64.64 fixed-point signer ~7× faster than emulated FP. A 2026 ePrint reports a C fixed-point signer ~2× slower than native float but an order of magnitude faster than emulated float, and another 2026 work reports the first constant-time 32.64 fixed-point FN-DSA signer in Cortex-M4 assembly. — from search summaries of [ePrint 2026/1915](https://eprint.iacr.org/2026/1915.pdf), [ePrint 2026/2046](https://eprint.iacr.org/2026/2046.pdf), [Design & Reuse/PQShield "Falcon without floating-point"](https://www.design-reuse.com/blog/56406-falcon-without-floating-point/). **I could not open the full texts (403/404), so exact speed-ups are unverified.**
- pqm4 "fndsa_provisional-512" on M4 (no double FPU): sign 22.5 M cycles, verify 0.40 M, keygen 67.7 M, sign stack ~42 KB. — [pqm4 benchmarks](https://github.com/mupq/pqm4/blob/master/benchmarks.md)
- A 2024 formal-verification paper found a discrepancy between Falcon's reference emulated FP multiplication and its claimed behavior, so emulation code itself has had bugs. — [ePrint 2024/321](https://eprint.iacr.org/2024/321)
- **Verification is integer-only.** It is a hash-to-point plus an NTT multiplication mod q=12289 and a norm check. This is consistent with pqm4's 0.40 M-cycle verify. — [Falcon spec site](https://falcon-sign.info/); verification structure from the spec (memory; consistent with the pqm4 numbers)

### Inferences
- For a 250-byte-packet radio the signature-size ranking (standardized or near-standard) is: LMS-192/W8 (~0.9 KB, stateful) < Falcon-512 (666 B, 3 packets) < LMS-256/W8 (~1.45 KB) < ML-DSA-44 (2.4 KB, 10 packets) << SLH-DSA (8–17 KB).
- **Falcon-512 on ESP32-C6 (RV32IMAC, no FPU):** verify is trivially cheap (~0.4 M M4 cycles, i.e. a few ms). Signing with emulated FP is ~22 M M4 cycles, i.e. ≥140 ms at 160 MHz, probably several hundred ms on RV32 (inference). That is acceptable for occasional signing, but it needs ~40 KB stack and a vetted constant-time emulation or fixed-point signer. Keygen (~68 M cycles) is fine as a one-time cost. Risk: FIPS 206 is not final, and the fixed-point variant may or may not be what FIPS 206 standardizes.
- An asymmetric deployment pattern works well: nodes that only *verify* (e.g. a firmware or authority signature) can use Falcon or LMS cheaply. Per-message node signing over the air is costly in bytes for every PQ option except the on-ramp multivariate schemes.
- UOV/MAYO/SNOVA/QR-UOV give 1-packet signatures but large public keys (pre-provision them in flash; 4 MB fits dozens of 46–66 KB UOV pks). They are not standardized and Round 3 runs ~2 years, so a standard is ~2028–2029 at the earliest (inference from NIST's stated timeline). MAYO's M4 stack (~160–250 KB) is large but fits within 512 KB SRAM.
- SQIsign's 200 B sig and 83 B pk are attractive on the radio, but signing is ~25 ms on a Xeon, which likely means many seconds or more on a 160 MHz RV32 (inference, no MCU data found).
- SLH-DSA-128s signing is ~24.6 G M4 cycles, i.e. ~2.5 minutes at 160 MHz. That is unusable for interactive signing, though verify (~24 M) is OK.
- Stateful LMS/XMSS require never reusing a one-time key index. On a node with flash wear and power loss, the state must be committed to flash *before* emitting the signature. This is the classic pitfall (well-known SP 800-208 requirement; I did not re-fetch SP 800-208 text).

### Gaps
- No RV32IMAC cycle counts for ML-DSA, Falcon, LMS or MAYO were found.
- The full text of the 2026 fixed-point FN-DSA papers was not accessible, so their cycle numbers are unverified.
- FIPS 206 IPD publication status and date are unverified as of Dec 2026.
- HAWK reference keygen FP usage is unverified. HAWK is withdrawn anyway.

---

## Q3. Hybrids and agency guidance/timelines

### Takeaway
Everyone (NIST, BSI, ANSSI, NCSC) converges on ML-KEM for key establishment. European agencies (BSI, ANSSI) **require or strongly recommend hybrid** (classical + PQ). NSA CNSA 2.0 requires the top parameter sets (ML-KEM-1024, ML-DSA-87, single-tree LMS/XMSS) and pure PQ by ~2030–2033. NIST IR 8547 (final, 27 Oct 2026) deprecates classical public-key algorithms after 2030 and disallows them after 2035. NIST names ML-KEM-768 as the default and is cautious about hybrid signatures.

### Cited findings
- **NIST IR 8547 final (27 Oct 2026):** RSA, ECDSA, EdDSA, FF/EC-DH/MQV and RSA key establishment are deprecated after 2030 and disallowed after 2035. The final version extends deprecation beyond the draft's 112-bit-only scope. ML-KEM-768 is the recommended default. A hybrid KEM can be FIPS-validated under SP 800-56C if at least one component is approved. Hybrid *signatures* "need to be carefully analyzed". Ascon (SP 800-232) is added to the approved symmetric primitives. The remaining 112-bit symmetric options are disallowed in 2030. — [CSA research note on IR 8547 final](https://labs.cloudsecurityalliance.org/research/csa-research-note-nist-ir8547-pqc-transition-20261030-csa-st/), [NIST IR 8547 PDF](https://nvlpubs.nist.gov/nistpubs/ir/2026/NIST.IR.8547.pdf) (cover only confirmed). The CSA note is internally inconsistent on whether "≥112-bit" scope still applies, so check the primary PDF.
- **CNSA 2.0 (NSA):** ML-KEM-1024 and ML-DSA-87 at all levels. ML-KEM-512/768 and ML-DSA-44/65 are not approved for NSS. Only single-tree LMS/XMSS for firmware signing. Software/firmware signing: prefer CNSA 2.0 by 2025, exclusive by 2030. Networking equipment exclusive by 2030; web/cloud and OS by 2033; overall completion 2035. — [postquantum.com CNSA 2.0 FAQ v2.1](https://postquantum.com/security-pqc/nsa-cnsa-2-0-faq-v2-1-update/), [Entrust explainer](https://www.entrust.com/resources/learn/what-is-cnsa-2-0) (secondary; NSA's own FAQ not fetched)
- **NCSC (UK):** by 2028, discovery and plan; 2028–2031, high-priority migrations; by 2035, full migration. There is a newer Aug 2026 PDF whose changes I did not verify. — [NCSC timelines](https://www.ncsc.gov.uk/guidance/pqc-migration-timelines), [Aug 2026 PDF](https://www.ncsc.gov.uk/sites/default/files/2026-08/Timelines-for-migration-to-post-quantum-cryptography.pdf)
- **EU joint statement (Nov 2024):** ANSSI, BSI, NL and 15 other member states say hybrid deployment "is becoming urgent". — [cyber.gouv.fr](https://cyber.gouv.fr/en/publications/jointly-led-international-publications/transitioning-to-post-quantum-cryptography/)
- **BSI:** requires hybrid for production use; accepts ML-KEM, FrodoKEM (and Classic McEliece until the Oct 2026 advisory). — [postquantum.com on BSI](https://postquantum.com/security-pqc/germany-bsi-pqc-deadlines-2030/)
- **ANSSI:** strongly recommends hybrid for long-lived protection; endorses ML-KEM, with FrodoKEM as a conservative option. — [ANSSI position](https://cyber.gouv.fr/publications/anssi-views-post-quantum-cryptography-transition), [ANSSI follow-up paper](https://cyber.gouv.fr/sites/default/files/document/follow_up_position_paper_on_post_quantum_cryptography.pdf)
- **X25519MLKEM768 (TLS):** client share 1216 B (1184 ML-KEM + 32 X25519), server share 1120 B (1088 + 32). The draft-ietf-tls-ecdhe-mlkem datatracker indicates publication as RFC 10024; I did not open the RFC. — [draft-ietf-tls-ecdhe-mlkem-00](https://www.ietf.org/archive/id/draft-ietf-tls-ecdhe-mlkem-00.html), [datatracker](https://datatracker.ietf.org/doc/draft-ietf-tls-ecdhe-mlkem/)

### Inferences
- A hybrid KEM costs only +32 B per direction for X25519 on top of ML-KEM (X25519 is ~0.1 packet), so hybrid is practically free on the air and satisfies BSI/ANSSI. Combining via a KDF over both shared secrets (and transcript) follows the SP 800-56C pattern NIST accommodates.
- A hybrid signature (Ed25519 + ML-DSA-44) costs +64 B sig / +32 B pk on top of 2,420/1,312 B, so the PQ part dominates. Composite-signature IETF drafts exist (LAMPS "pq-composite-sigs"), but I did not verify their 2026 status.
- CNSA 2.0 parameter sets (ML-KEM-1024 = 7 packets each way, ML-DSA-87 = 19 packets per signature) are a poor fit for LoRa. A non-NSS project is free to follow NIST's default ML-KEM-768, or ML-KEM-512 if it accepts the policy deviation (BSI/ANSSI generally ask for level ≥3; this is from memory, see Gaps).

### Gaps
- BSI TR-02102-1 exact minimum parameter sets for ML-KEM/ML-DSA (my recollection: ML-KEM-768/1024 and ML-DSA-65/87 recommended, -512/-44 not) were not verified this session.
- Status of the IETF composite ML-DSA draft (draft-ietf-lamps-pq-composite-sigs) in Dec 2026 is not verified.
- NSA's primary CNSA 2.0 FAQ was not fetched.

---

## Q4. Symmetric side: Grover, AES-256/ChaCha20/SHA-2/Ascon, PSK

### Takeaway
Grover gives at most a quadratic speed-up that parallelizes poorly. NIST's security categories are *defined* relative to AES-128/192/256 key search, and agencies consider AES-128 practically safe and 256-bit keys a comfortable margin. A pre-shared 256-bit symmetric key with AES-256-GCM, ChaCha20-Poly1305 or Ascon-AEAD128 and SHA-256+/HKDF already gives post-quantum confidentiality and authenticity. What it lacks is key distribution, forward secrecy, and compromise containment, which are the parts a KEM/signature provides.

### Cited findings
- NIST categories 1/3/5 are defined as at least as hard as key recovery on AES-128/192/256. NIST's MAXDEPTH bound on serial quantum computation limits Grover's practical speed-up. — summary of [arXiv 1910.01700](https://arxiv.org/pdf/1910.01700.pdf) and the NIST call (via search)
- The NCSC paper presented at the 5th NIST PQC conference: Grover "in theory" halves AES security, but counting only queries is misleading once circuit cost and parallelization are included. It concludes that 256-bit block ciphers and hash functions remain secure against Grover. — [On the practical cost of Grover (NIST conference paper)](https://csrc.nist.gov/csrc/media/Events/2024/fifth-pqc-standardization-conference/documents/papers/on-practical-cost-of-grover.pdf)
- Concrete quantum resource estimates for Grover on AES: [Grassl et al., arXiv 1512.04965](https://arxiv.org/abs/1512.04965)
- The argument that 128-bit symmetric keys are still fine post-quantum: [Valsorda, "128 bits"](https://words.filippo.io/128-bits/)
- Ascon (NIST SP 800-232, lightweight AEAD/hash/XOF) is now an approved symmetric primitive per IR 8547 final. — [CSA note](https://labs.cloudsecurityalliance.org/research/csa-research-note-nist-ir8547-pqc-transition-20261030-csa-st/); SP 800-232 itself: [csrc.nist.gov/pubs/sp/800/232/final](https://csrc.nist.gov/pubs/sp/800/232/final) (URL from memory, not fetched)
- CNSA 2.0 requires AES-256 and SHA-384/512. — [Entrust CNSA 2.0](https://www.entrust.com/resources/learn/what-is-cnsa-2-0)

### Inferences
- A PSK mesh with AES-256 or ChaCha20 (256-bit key) is "post-quantum" for confidentiality *as long as the key never travelled under classical public-key crypto*. Harvest-now-decrypt-later only works by breaking the key exchange, and here there is none.
- PSK weaknesses are not quantum-related: no forward secrecy unless you ratchet (hash-chain the key), and a single node capture exposes all traffic under a network-wide key. A cheap PQ-safe improvement is a symmetric ratchet (HKDF/SHA-256 or Ascon-XOF) plus per-pair keys.
- Ascon-AEAD128 has a 128-bit key. That is NIST category 1 equivalent and likely fine (see NCSC/Valsorda), but CNSA-style policies want 256-bit keys, which means AES-256 or ChaCha20.
- On an RV32 core without AES instructions, ChaCha20 or Ascon are naturally constant-time in software. Table-based AES is not, and that is a side-channel pitfall unrelated to PQ (general knowledge, not sourced here).

### Gaps
- The NIST PQC FAQ wording on AES and Grover was not fetched directly; only secondary quotes were seen.
- SP 800-232 publication details (Aug 2025) were not re-verified this session.

---

## Q5. Implementation attacks on embedded PQC and mitigations

### Takeaway
The dominant embedded risks are timing leaks introduced by compilers or by the CPU (KyberSlash: variable-time division), power/EM side channels on NTT, decoding and rejection sampling (practical on Cortex-M4 even against first-order masked ML-DSA), and fault injection. Falcon signing adds floating-point timing risks. For a radio mesh where attackers can time responses remotely, constant-time code is mandatory. Masking is costly and mostly matters if physical capture of nodes is in the threat model.

### Cited findings
- **KyberSlash (TCHES 2025, issue 2, pp. 209–234):** secret-dependent divisions in Kyber reference code and several libraries. `-Os` stops gcc from turning division into multiplication, which exposes hardware `div` timing. Key recovery takes minutes (KyberSlash2) to hours (KyberSlash1). It was demonstrated on Raspberry Pi 2 (Cortex-A7) and Cortex-M4. The reference repo was patched 1 Dec 2023; libraries patched quickly. — [ePrint 2024/1049](https://eprint.iacr.org/2024/1049), [TCHES](https://tches.iacr.org/index.php/TCHES/article/view/12046), [kyberslash.cr.yp.to](https://kyberslash.cr.yp.to/papers.html)
- A power-analysis attack on ML-KEM on Cortex-M4 targeting the same division/compression steps reaches full key recovery in ~30 s. — [ePrint 2024/2051](https://eprint.iacr.org/2024/2051.pdf)
- ML-DSA: a horizontal non-profiled attack on the matrix-vector product works against unprotected *and first-order masked* implementations (ACM CCS 2026). — [ePrint 2026/1904](https://eprint.iacr.org/2026/1904.pdf)
- Leakage from rejected signing iterations enables attacks, and "hedged signing offers no protection against this attack". — [ePrint 2026/056](https://eprint.iacr.org/2026/056)
- ML-DSA subkey recovery from leaky signatures needs 37–68× fewer relations than before. — [ePrint 2026/472](https://eprint.iacr.org/2026/472)
- Countermeasures: random-delay insertion (ePrint 2026/2933), masked modular reduction (2026/711, ~6× area overhead context), and SUCRE shuffle-and-unmask for rejection sampling (2026/2248). Masking adds significant latency in software. — [2026/2933](https://eprint.iacr.org/2026/2933), [2026/711](https://eprint.iacr.org/2026/711), [2026/2248](https://eprint.iacr.org/2026/2248)
- Masked ML-DSA design questions (Boolean vs arithmetic masking of y), CRYPTO 2025. — [slides](https://iacr.org/submit/files/slides/2025/crypto/crypto2025/276/276_slides.pdf)
- Fault injection (clock glitching) against ML-KEM/ML-DSA on MCUs: PROACT 2025 lectures (Dubrova). — [slides](https://proact-school.cs.ru.nl/assets/uploads/slides/PROACT2025.pdf)
- Falcon: native double-FPU signing on Cortex-M7 boards showed timing irregularities, and emulated FP has had correctness discrepancies. — see Q2 ([ePrint 2025/123](https://eprint.iacr.org/2025/123.pdf), [ePrint 2024/321](https://eprint.iacr.org/2024/321))

### Inferences
- **RV32IMAC-specific risk:** the M extension's `DIV`/`REM` and possibly `MUL` latency may be operand-dependent on a given core, which is exactly the KyberSlash class. Mitigations:
  - use post-Dec-2023 code (PQClean/pq-crystals/mlkem-native style, with no `/` or `%` on secrets);
  - grep the disassembly for `div`/`rem` in secret-handling functions;
  - do not rely on `-O2` vs `-Os` behavior.
  The ESP32-C6 core's division timing is unverified; another researcher covers ESP32 specifics.
- Remote timing over LoRa is noisy (hundreds of ms airtime), but decapsulation failures or "retry" behavior can act as a plaintext-checking oracle (KyberSlash2-like). Use the FO-transform implicit rejection exactly as FIPS 203 specifies and keep error handling uniform.
- For ML-DSA, prefer deterministic-hedged signing as in FIPS 204, but note the rejection-loop leakage above. If node capture is in scope, first-order masking is not sufficient by itself according to the 2026 results.
- Falcon on an FPU-less core avoids FPU timing quirks entirely when integer emulation or fixed-point is used. The risk moves to the correctness and constant-timeness of that emulation code.
- General: verify-only roles (Falcon/ML-DSA/LMS verification) handle only public data and are largely immune to secret-key side channels. Signers and decapsulators are the exposure points.

### Gaps
- "Clangover" (2024, compiler-introduced branch in ML-KEM decoding) and the "Falcon Down" (2021) EM attack on Falcon's FFT are known to me from memory but were not re-sourced this session, so they are **unverified** here.
- Fault-attack specifics on RISC-V MCUs were not found.
- No published side-channel evaluation specific to RV32IMAC microcontrollers was located.
