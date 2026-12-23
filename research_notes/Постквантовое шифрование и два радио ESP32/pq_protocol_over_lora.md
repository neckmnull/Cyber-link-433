# Post-quantum secure messaging protocol over a slow, lossy LoRa 433 MHz link

Scope note: these are a researcher's notes for the report writer, written as of December 2026. Algorithm sizes are the published ones. ESP32 benchmarks are out of scope. Items marked **[UNVERIFIED]** come from background knowledge or from a canonical spec that was not fetched in this session. Check them before citing them as facts.

Assumptions behind the numbers below (my own model; the report should state it):
- Radio: SX1268, BW 125 kHz, CR 4/5, 8-symbol preamble, explicit header, PHY CRC on, LDRO on automatically when T_sym >= 16 ms (that is, SF11/SF12 at 125 kHz).
- Fragment model: 250 B PHY payload per fragment = **230 B of useful payload + 20 B of overhead**. The overhead covers the existing 6 B header, about 4 B of fragment info (session/handshake id, index/total), CRC-16 and some spare. The SX126x LoRa length field is 8-bit, so a single LoRa packet is at most 255 B. The current custom frame (6 + up to 256 + 2) therefore cannot actually reach a 256 B payload. That is an inference from the 8-bit length field and should be checked against the datasheet.
- The airtime numbers were computed with the Semtech formula in a script (`toa.py`, `hs.py` in the session scratchpad). They are analytical and exclude ACKs, retries and the inter-frame gaps that listen-before-talk adds.

---

## 1. Airtime math: time and fragments for PQ objects; duty-cycle impact

### Takeaway
At SF7/BW125 a full 250 B LoRa frame takes about 0.39 s. A single ML-KEM-768 public key needs 6 fragments (about 2.0 s of airtime), and an ML-DSA-44 signature needs 11 fragments (about 4.1 s). At SF12 these grow about 23-fold, to 47 s and 94 s, and the 1% duty cycle stretches that to more than an hour. On 433 MHz, PQ public-key material is affordable at SF7 for a rare handshake, but only if keys are pinned, signatures are avoided and handshakes are rare. At SF12 it is impractical.

### Cited Findings
- LoRa time-on-air formula (Semtech, SX127x/SX126x datasheets; AN1200.13 "LoRa Modem Designer's Guide"): T_sym = 2^SF / BW; T_preamble = (N_preamble + 4.25)·T_sym; N_payload = 8 + max(ceil((8·PL − 4·SF + 28 + 16·CRC − 20·IH) / (4·(SF − 2·DE)))·(CR+4), 0); ToA = T_preamble + N_payload·T_sym. — [Semtech AN1200.13 (via semtech.com, not fetched in this session) **[UNVERIFIED URL]**](https://www.semtech.com/uploads/documents/LoraDesignGuide_STD.pdf). The formula itself is well established and also appears in the SX1261/2 datasheet §6.1.4.
- Computed single-frame ToA (CR4/5, 8-symbol preamble, CRC on): **SF7: 255 B = 399.6 ms, 250 B = 389.4 ms, 51 B = 102.7 ms, 20 B = 56.6 ms. SF9: 250 B = 1.23 s. SF10: 250 B = 2.25 s. SF12: 250 B = 8.86 s, 51 B = 2.47 s.** (Own calculation with the formula above.)
- Computed fragment counts and airtime per object (230 B useful payload per fragment; "1%" and "10%" are the minimum wall-clock time if airtime is spread evenly under that duty cycle):

| Object | Bytes | Fragments | SF7 airtime | SF7 @1% | SF7 @10% | SF9 airtime | SF12 airtime | SF12 @1% |
|---|---|---|---|---|---|---|---|---|
| X25519 public key | 32 | 1 | 0.10 s | 10 s | 1 s | 0.33 s | 2.5 s | 4 min |
| Ed25519 signature | 64 | 1 | 0.15 s | 15 s | 1.5 s | 0.47 s | 3.5 s | 6 min |
| ML-KEM-512 ek | 800 | 4 | 1.38 s | 2.3 min | 14 s | 4.4 s | 31.5 s | 52 min |
| ML-KEM-512 ct | 768 | 4 | 1.34 s | 2.2 min | 13 s | 4.2 s | 30.5 s | 51 min |
| ML-KEM-768 ek | 1184 | 6 | 2.05 s | 3.4 min | 20 s | 6.5 s | 46.7 s | 78 min |
| ML-KEM-768 ct | 1088 | 5 | 1.86 s | 3.1 min | 19 s | 5.9 s | 42.3 s | 71 min |
| X25519+ML-KEM-768 share | 1216 | 6 | 2.10 s | 3.5 min | 21 s | 6.6 s | 47.9 s | 80 min |
| Falcon-512 public key | 897 | 4 | 1.53 s | 2.6 min | 15 s | 4.8 s | 34.8 s | 58 min |
| Falcon-512 signature (~666) | 666 | 3 | 1.14 s | 1.9 min | 11 s | 3.6 s | 25.9 s | 43 min |
| ML-DSA-44 public key | 1312 | 6 | 2.24 s | 3.7 min | 22 s | 7.1 s | 51.0 s | 85 min |
| ML-DSA-44 signature | 2420 | 11 | 4.12 s | 6.9 min | 41 s | 13.0 s | 93.8 s | 156 min |
| Classic McEliece-348864 ct | 96 | 1 | 0.19 s | 19 s | 2 s | 0.62 s | 4.6 s | 8 min |

  (Own calculation.)
- Under a 1%-per-hour budget (36 s of airtime per hour), a node can send about **92 full 250 B frames per hour at SF7**, but only **about 4 per hour at SF12**. At 10% it can send about 924 per hour at SF7. (Own calculation.)
- Independent cross-check for LoRaWAN EU868 (222 B/frame at DR5/SF7, 51 B at DR0/SF12; SF12, BW125, CR4/5, 1% duty cycle): ML-KEM-768 ek = 6 frames at DR5 and 24 at DR0, about 1.8 h. ML-KEM-768 ct = 5 frames at DR5 and 22 at DR0, about 1.6 h. ML-DSA-44 pk = 26 DR0 frames, 1.9 h. ML-DSA-44 sig = 48 DR0 frames, 3.6 h. FN-DSA-512 (Falcon) signature max 752 B = 15 frames, 1.1 h. SLH-DSA-128s = 155 frames, 12 h. MAYO-2 sig (186 B) = 4 frames, 14 min. The authors note that the table ignores fragmentation headers, retransmissions and ACKs. — [Żarski et al., "Brief introduction to post-quantum cryptography in industrial applications", arXiv:2611.12479 (preprint, 2026), §5.3, Table 8](https://arxiv.org/html/2611.12479)
- The same paper: "no standardised KEM has keys or ciphertexts below about 700 bytes". A Falcon-512 signature needs about a third of the frames of an ML-DSA-44 signature. Its recommended mitigation for LoRaWAN is to terminate PQC at the gateway and network server, with symmetric root keys provisioned at manufacture, which Shor's algorithm does not threaten. — [arXiv:2611.12479](https://arxiv.org/html/2611.12479)
- EU 433 MHz rules (CEPT ERC Recommendation 70-03, Annex 1, non-specific SRDs): **433.050–434.790 MHz: 10 mW e.r.p., duty cycle ≤ 10%**. There is also a 1 mW e.r.p. entry with no duty-cycle limit, and a 434.040–434.790 MHz entry at 10 mW with no duty-cycle limit but channel spacing ≤ 25 kHz. Duty cycle is defined as the share of maximum transmitter "on" time on one carrier relative to **one hour**. Sources disagree about whether the 434.04–434.79 sub-band is unrestricted or limited to ≤ 10%. — [CEPT ERC/REC 70-03 (docdb.cept.org)](https://docdb.cept.org/download/1698); [EFIS Annex 1 table](https://efis.cept.org/adhoc_grabber.jsp?annex=4)
- Implications of the 434.04–434.79 MHz sub-band: channel spacing ≤ 25 kHz is incompatible with LoRa BW125 (125 kHz). LoRa at BW125 on 433 MHz in the EU therefore normally falls under the **10 mW / 10%** entry, not the 1% figure common at 868 MHz. This is an inference from the table and needs checking against the current edition of 70-03 and national rules. Russia and Kazakhstan have their own regimes. — [ERC/REC 70-03](https://docdb.cept.org/download/1698) plus inference.
- Concrete reference for the packet cost of Reticulum, an existing LoRa mesh: setting up an encrypted and verified link takes "3 packets, totalling 297 bytes" (X25519/Ed25519, classical). That is about 2.6 times smaller than even the smallest pinned ML-KEM-512 handshake below. — [Reticulum README](https://github.com/markqvist/Reticulum)

### Inferences
- Packet loss is the dominant factor, more than raw airtime. With independent per-frame loss p, an n-fragment message arrives whole with probability (1−p)^n. At p = 10%: 1 fragment 0.90, 4 fragments 0.66, 6 fragments 0.53, 11 fragments 0.31, 21 fragments 0.11. At p = 20%: 21 fragments only 0.009. So **retransmission must be selective, per fragment** (SACK bitmap), or the message must be erasure-coded (see §5). Retrying a whole message is hopeless. (Own calculation.)
- SF7 at 10% on 433 MHz allows even a "heavy" handshake (about 4.5 KB, 21 fragments, about 8 s of airtime) once a day or once per session, with no duty-cycle problem. At SF12 every kilobyte costs about 40 s of airtime, so PQ public keys must never go over the air at SF12.
- With two radios per node, the channel duty-cycle budget can be doubled (different carriers) and handshake fragments can be striped over both. This is an inference. Whether ERC 70-03 counts the duty cycle per carrier or per device should be checked in national rules.

### Gaps
- The Semtech AN1200.13 PDF and the SX1261/2 datasheet section were not fetched in this session. The formula is reproduced from background knowledge and cross-checked against standard reference values (399.6 ms for 255 B at SF7).
- The current edition of ERC/REC 70-03 (after 2019 amendments) and national 433 MHz rules (RU/KZ) were not checked.

---

## 2. Existing PQ protocol designs suitable for constrained/LPWAN links

### Takeaway
No deployed LoRa mesh (Meshtastic, MeshCore, Reticulum) has post-quantum key exchange as of December 2026. All of them use X25519/Ed25519 with AES. The relevant designs come from other domains. They are PQNoise (KEMs in place of DH, with implicit KEM-based authentication), PQ-WireGuard and Rosenpass (KEMs plus static keys pinned out of band, small ciphertexts on the wire), Signal PQXDH/SPQR (hybrid: X25519 + ML-KEM, ML-KEM keys erasure-coded and sent in chunks) and KEMTLS (authentication via KEM without signatures). Academic LoRaWAN PQC work exists (Figlarz and Hessel 2024, a CSIDH root-key renewal paper), but the dominant recommendation is: do not carry PQ public keys over the air, use pre-provisioned material.

### Cited Findings
**PQNoise / Noise with KEMs**
- "Post Quantum Noise" (Angel, Dowling, Hülsing, Schwabe, Weber, ACM CCS 2022) builds PQNoise. It shows that the DH operations in Noise can be replaced securely with KEMs, since there is no efficient PQ non-interactive key exchange. The paper analyses the security of the hash chains and benchmarks the base patterns. — [pqnoise paper PDF (cryptojedi.org)](https://www.cryptojedi.org/papers/pqnoise-20220519.pdf); [White Rose eprints](https://eprints.whiterose.ac.uk/200389/)
- NoisePQC++ (arXiv 2608.00954, 2026): a C++23 implementation of all 13 published PQNoise patterns plus hybrid ECDH+PQC variants with ML-KEM. — [arXiv:2608.00954](https://arxiv.org/pdf/2608.00954)
- IETF draft "KEM-based Authentication for EDHOC" (draft-pocero-authkem-ikr-edhoc-03, April 2026) applies the PQNoise transformation to the Noise-IK pattern for EDHOC, a lightweight AKE for constrained IoT. — [IETF draft](https://www.ietf.org/archive/id/draft-pocero-authkem-ikr-edhoc-03.html)
- The Noise Protocol Framework supports the `psk` modifier (psk0…psk2), which mixes a pre-shared symmetric key into the handshake. With a secret PSK the session stays confidential against a quantum adversary even if the DH is broken. — [Noise spec, §9 "Pre-shared symmetric keys" **[UNVERIFIED, not fetched]**](https://noiseprotocol.org/noise.html)

**PQ-WireGuard / Rosenpass**
- PQ-WireGuard (Hülsing, Ning, Schwabe, Weber, Zimmermann, IEEE S&P 2021, ePrint 2020/379) replaces the DH handshake of WireGuard with a generic KEM construction. — [ePrint 2020/379](https://eprint.iacr.org/2020/379.pdf)
- Rosenpass: the static keys are Classic McEliece 460896, and "the public keys of these keypairs are not transmitted over the wire during the protocol". They are exchanged out of band, and only the small ciphertexts travel. Every two minutes Rosenpass derives a new PQ key and feeds it to WireGuard as the PSK. The whitepaper itself warns that the hybrid Rosenpass+WireGuard setup still has a weakness tied to WireGuard, so check its wording. — [Rosenpass whitepaper (mirror)](https://bienkma.github.io/books/rosenpass-whitepaper.pdf); [rosenpass crate source](https://docs.rs/crate/rosenpass/latest/source/src/pqkem.rs)
- Classic McEliece sizes: 348864 has pk = 261,120 B and ct = 128 B (round-3 table; the later version without plaintext confirmation is 96 B **[UNVERIFIED]**). 460896 has pk = 524,160 B and ct = 188 B. — [NIST NCCoE presentation](https://www.nccoe.nist.gov/sites/default/files/2021-10/18-tlanje-20201007-short.pdf); [code-based crypto survey, arXiv:2201.07119](https://arxiv.org/pdf/2201.07119). ISO standardized Classic McEliece in June 2026, per [draft-josefsson-mceliece-05](https://www.ietf.org/archive/id/draft-josefsson-mceliece-05.html).
- In April 2026 the WireGuard mailing list discussed "message type 5/6 for PQC" with a 156-byte McEliece ciphertext. This is a discussion, not a spec. — [WireGuard list, April 2026](https://lists.zx2c4.com/pipermail/wireguard/2026-April/009560.html)

**Signal PQXDH / SPQR (Triple Ratchet)**
- SPQR (October 2025) is a third, PQ ratchet that runs in parallel with the Double Ratchet. The Double Ratchet key and the SPQR key both go into a KDF to produce a mixed key, so an attacker must break both ECC and ML-KEM. — [Signal blog: SPQR](https://signal.org/blog/spqr/)
- Chunking: ML-KEM-768 EK = 1184 B is split into 37 chunks and CT = 1088 B into 34 (by calculation about 32 B per chunk; the blog does not give the chunk size). Erasure codes mean "any N chunks in any order" reconstruct the message. An attacker then has to drop every message after chunk N−1, which is an obvious DoS, instead of one chosen chunk. — [Signal blog: SPQR](https://signal.org/blog/spqr/)
- Incremental ML-KEM: Alice first sends 64 B "EK1" (the 32 B seed ρ plus the 32 B hash H(EK)). Bob uses it to precompute most of the ciphertext (CT1) before the rest of EK2 arrives, then CT2. — [Signal blog: SPQR](https://signal.org/blog/spqr/); [ML-KEM Braid spec](https://signal.org/docs/specifications/mlkembraid/)
- Erasure coding turns "one long message every 50 epochs" into a steady stream of chunks attached to ordinary messages (the Triple Ratchet design; Eurocrypt 2025). — [Dodis et al., NYU/PQShield paper](https://cs.nyu.edu/~dodis/ps/migrating.pdf); [NIST 6th PQC conference slides](https://csrc.nist.gov/csrc/media/events/2025/sixth-pqc-standardization-conference/post-quantum%20ratcheting%20for%20signal.pdf)
- PQXDH (2023): X3DH plus a one-time ML-KEM (Kyber-1024) prekey; the KEM secret is mixed into the KDF alongside the DH outputs. — [Signal PQXDH spec **[UNVERIFIED, not fetched]**](https://signal.org/docs/specifications/pqxdh/)
- Apple iMessage PQ3 (2024): a hybrid of P-256 ECDH and Kyber-1024, with periodic PQ rekeying (not on every message) to save bandwidth. — [Apple Security blog: PQ3 **[UNVERIFIED, not fetched]**](https://security.apple.com/blog/imessage-pq3/)

**KEMTLS / KEM authentication without signatures**
- KEMTLS (Schwabe, Stebila, Wiggers, CCS 2020): the server authenticates by decapsulating a KEM ciphertext against its static key instead of signing, which saves bytes and CPU. — [ePrint 2020/534 **[UNVERIFIED, not fetched]**](https://eprint.iacr.org/2020/534)
- HPQ-AKE (arXiv:2610.12024; accepted in High-Confidence Computing, Oct 2026): a "sign-less" hybrid AKE with ML-KEM-768 for secrecy and RSA-OAEP for implicit mutual authentication. The modelled handshake is **5,668 B against 13,009 B** for hybrid TLS 1.3 (−56.4%). Evaluation: a 50 kbps satellite-like link; LoRa is not considered. — [arXiv:2610.12024](https://arxiv.org/abs/2610.12024)

**LPWAN, 802.15.4 and BLE research**
- LoRaWAN plus a PQ KEM: Figlarz and Hessel, "Enhancement in LoRaWAN's security with post-quantum key encapsulation method", IEEE WF-IoT 2024, pp. 804–809, and Figlarz's PUCRS PhD thesis (2025). The results were not read. — [Figlarz thesis (PUCRS)](https://tede2.pucrs.br/tede2/bitstream/tede/11682/2/GABRIEL_ROSSI_FIGLARZ_TES.pdf)
- LoRaWAN root-key renewal with CSIDH and PQ signatures (SBSeg 2025). The motivation is that the OTAA/Rejoin procedure updates session keys but has no mechanism to renew the static root keys. — [Saldanha et al., SBSeg 2025](https://sol.sbc.org.br/index.php/sbseg/article/view/36631)
- Matter over Thread (802.15.4): a drop-in ML-KEM-768 + ML-DSA-44 handshake grows from 1.6 KB to 22.8 KB. A hybrid P-256 + ML-KEM-512 with a cached device chain fits within current limits. — [arXiv:2610.13026](https://arxiv.org/pdf/2610.13026)
- Energy cost of PQ key exchange over BLE and LoWPAN (QUT): severe fragmentation, prolonged radio activity and high overhead. — [arXiv:2602.18708](https://arxiv.org/html/2602.18708v1)
- IETF draft-rfcxml-pqc-key-fragmentation-00 (Sept 2026, Comcast): recommendations for fragmenting PQC keys in low-power protocols, including LPWAN. — [IETF draft](https://www.ietf.org/archive/id/draft-rfcxml-pqc-key-fragmentation-00.html)
- NIST 2022 presentation "Constrained radio networks, small ciphertexts" on the need for small KEM ciphertexts in radio networks. — [NIST CSRC](https://csrc.nist.gov/presentations/2022/constrained-radio-networks-small-ciphertexts)

**Current LoRa meshes (all classical)**
- **Meshtastic**: channels use AES-128/256-CTR under a PSK with no integrity check. The nonce is packetID (64-bit) ‖ senderNodeNum (32-bit) ‖ block counter. Since 2.8.1 there is an experimental AES-CCM option (`use_aead`) with a 12 B tag and AD = sender and destination node numbers. DMs (since 2.5): X25519 → SHA-256 → AES-256-CCM with an **8 B tag**, no AD and a 4 B random extra nonce, 12 B overhead in total. Signatures use XEdDSA (64 B) inside the encrypted Data. The node number is CRC-32 of the public key, with TOFU binding. There is an 8 B HMAC ack-proof (advisory). No general replay protection is described. **No PQ plans are mentioned.** — [Meshtastic encryption technical reference](https://meshtastic.org/docs/development/reference/encryption-technical/); [Meshtastic 2.5 PKC blog](https://meshtastic.org/blog/introducing-new-public-key-cryptography-in-v2_5/)
- Meshtastic CVE-2025-53627 / GHSA-377p-prwp-4hwf: when the `pki_encrypted` flag is missing, the firmware silently fell back to AES-CTR under the channel PSK. Anyone holding the channel key could forge "PKC" DMs (fixed in 2.7.15). This is a lesson about downgrade and implicit fallback. — [GHSA-377p-prwp-4hwf](https://github.com/meshtastic/firmware/security/advisories/GHSA-377p-prwp-4hwf); [NVD CVE-2025-53627](https://nvd.nist.gov/vuln/detail/cve-2025-53627)
- **MeshCore**: Ed25519 identities, X25519 ECDH, AES-128 (most sources say ECB with zero padding; DeepWiki says CBC), and HMAC-SHA256 **truncated to 2 B** (a 1:65536 forgery chance). Encrypt-then-MAC. The packet is at most 255 B, and the source hash is 1 B. The sources conflict on mode and MAC length. — [MeshCore spec (third-party) crypto](https://swaits.github.io/meshcore-spec/v0.1.0/14-crypto.html); [eastmesh wiki](https://wiki.eastmesh.au/meshcore/encryption/); [MeshCore packet format](https://docs.meshcore.io/packet_format/)
- **Reticulum**: X25519 plus Ed25519. Per-packet or per-link ephemeral ECDH keys, AES-256-CBC with PKCS7 and HMAC-SHA256 (32 B tag), 16 B destination hashes. A link costs 3 packets / 297 B. Not externally audited (older PyPI pages say AES-128). — [Reticulum GitHub](https://github.com/markqvist/Reticulum); [rns PyPI 0.2.8](https://pypi.org/project/rns/0.2.8); [@reticulum/core Link docs](https://jsr.io/@reticulum/core/doc/~/Link)

### Inferences
- The closest ready-made design template for this mesh is **Rosenpass / PQ-WireGuard applied to LoRa**: static PQ public keys pinned at deployment (QR code, USB, provisioning), a handshake carrying only KEM ciphertexts plus an X25519 ephemeral (hybrid), and the output fed into a symmetric session key or ratchet. Second best is **PQNoise KK/IK with the psk modifier**.
- The Signal SPQR idea (erasure-coded chunks plus incremental ML-KEM) maps directly onto lossy LoRa. Chunks can travel in data frames as "piggyback", or as separate fragments with a fountain/RS code. This handles loss without per-fragment ACKs.
- MeshCore and Meshtastic show what to avoid: 2 B MACs, unauthenticated CTR, TOFU without verification, silent downgrade.

### Gaps
- The Figlarz/Hessel papers (an ML-KEM-based LoRaWAN join?) were not read, so their airtime and energy numbers are unknown.
- I found no PQ plans or discussions from Reticulum, Meshtastic or MeshCore. The searches returned nothing, which is a signal but not proof that none exist. LXMF/Reticulum GitHub discussions were not checked directly.
- The PQXDH, KEMTLS and Apple PQ3 specs were not fetched; their details are from background knowledge.

---

## 3. Minimizing over-the-air bytes

### Takeaway
The biggest saving is **never to send public keys over the air**: pin static ML-KEM keys at deployment (or use a PSK), send only ciphertexts, run a hybrid handshake rarely, and then use a cheap symmetric ratchet. Budget comparison: PSK+X25519 = 112 B / 2 frames. Pinned ML-KEM-512 KEM-auth = 1.6 KB / 8 frames. With PQ forward secrecy = 3.2 KB / 15 frames. ML-DSA-44 signatures = 7.2 KB / 32 frames.

### Cited Findings
- Rosenpass pins static McEliece keys out of band, and only ciphertexts go over the network. — [Rosenpass whitepaper](https://bienkma.github.io/books/rosenpass-whitepaper.pdf)
- The LoRaWAN PQC recommendation is provisioned symmetric keys at manufacture plus PQC at the gateway; Shor does not threaten symmetric keys. — [arXiv:2611.12479 §5.3](https://arxiv.org/html/2611.12479)
- Matter/Thread: a cached device chain plus hybrid ML-KEM-512 fits current frame limits, while a drop-in ML-KEM-768/ML-DSA-44 handshake bloats to 22.8 KB. — [arXiv:2610.13026](https://arxiv.org/pdf/2610.13026)
- KEM authentication instead of signatures saves 56% of bytes in HPQ-AKE. — [arXiv:2610.12024](https://arxiv.org/abs/2610.12024)
- Rekey interval: Rosenpass issues a new PQ PSK every 2 minutes (for IP links; on LoRa this should be far rarer). — [Rosenpass whitepaper](https://bienkma.github.io/books/rosenpass-whitepaper.pdf)
- Apple PQ3 rekeys PQ periodically rather than on every message, which saves bandwidth **[UNVERIFIED]**. — [Apple PQ3 blog](https://security.apple.com/blog/imessage-pq3/)
- Meshtastic channel broadcasts use one shared channel PSK (a group key). It is a symmetric key and therefore not threatened by Shor. — [Meshtastic encryption technical](https://meshtastic.org/docs/development/reference/encryption-technical/)
- **Handshake budget options** (own calculation; frames = 230 B useful; tag 16 B; about 8 B of IDs per message; two messages, I→R and R→I):

| Option | Bytes on air | Fragments | SF7 | SF9 | SF12 | Properties |
|---|---|---|---|---|---|---|
| A. PSK + X25519 (Noise NNpsk0/KKpsk, WireGuard PSK) | 112 | 2 | 0.28 s | 0.9 s | 6.6 s | PQ confidentiality only while the PSK is secret; PQ-FS is lost if the PSK leaks |
| B. Pinned static ML-KEM-512 (KEM-auth "KK") + X25519 eph | 1,648 | 8 | 2.8 s | 9.0 s | 65 s | mutual implicit auth; PQ secrecy depends on the static keys (no PQ-FS) |
| C. As B but ML-KEM-768 | 2,288 | 10 | 3.9 s | 12.3 s | 88 s | same, higher security level |
| D. B + ephemeral ML-KEM-512 (PQ-FS) | 3,216 | 15 | 5.5 s | 17.4 s | 125 s | full PQ forward secrecy |
| E. C + ephemeral ML-KEM-768 | 4,560 | 21 | 7.8 s | 24.6 s | 177 s | maximum, "Signal-grade" |
| F. ML-DSA-44 signatures + eph ML-KEM-768 (keys pinned) | 7,160 | 32 | 12.2 s | 38.5 s | 277 s | signature-based, too heavy |
| G. Falcon-512 signatures + eph ML-KEM-512 | 2,948 | 14 | 5.1 s | 16.0 s | 115 s | compact signatures; Falcon signing is complex to implement correctly (floating point) **[UNVERIFIED claim]** |
| H. Rosenpass-like: McEliece-348864 static ct + eph ML-KEM-512 | ~1,808 | 8 | 3.1 s | 9.7 s | 70 s | pinned pk of 261 KB per peer: impractical for ESP32 flash with N peers |

### Inferences
- **Recommended design (for the report):**
  1. **Deployment:** each node holds a long-term ML-KEM-768 (or 512) key pair plus an X25519 key. The public keys of all mesh members are pinned at provisioning (USB/QR), along with optionally a group PSK of 32 B. Public keys are **never** transmitted over the air. This removes the TOFU problem Meshtastic has.
  2. **Pairwise session (once per long period, e.g. 24 h, after reboot, or after N messages):** a hybrid KEM-auth handshake in the PQNoise-KK/KEMTLS style (option B/C), optionally plus psk mixing (A as an extra layer). If PQ-FS is needed, add an ephemeral ML-KEM (D), accepting 15 fragments.
  3. **Data phase:** a symmetric chain ratchet (KDF per message, or per N messages) inside the session, with the occasional "PQ rekey" carried as erasure-coded chunks inside ordinary frames, SPQR-style.
  4. **Broadcast/group:** a group key (PSK or a key distributed by KEM to every member) plus per-sender nonces. Symmetric AEAD is quantum-resistant at 256-bit keys.
- Option A (PSK) is the cheapest "quantum-resistant against harvest-now-decrypt-later" mode, but it gives no PQ forward secrecy if the PSK is compromised, and no per-node authentication if the PSK is shared by the group. With pinned pairwise PSKs (N·(N−1)/2 keys, trivial for a small mesh), A gives mutual authentication.
- An ML-KEM-768 ciphertext fits in 5 fragments, so a "half-handshake" (I→R only: ct to R's static key plus X25519) gives a one-way KEM-auth channel with **0-RTT**, like Noise IK / PQXDH. That suits the store-and-forward character of a mesh.

### Gaps
- No standardized "PQNoise + psk" pattern names or test vectors for a LoRa context were found.
- Exact KDF/transcript details for combining X25519 and ML-KEM (e.g., an X-Wing-like combiner) were not researched in this session. There is a related paper on transcript-bound hybrid combiners ([arXiv:2609.21273](https://arxiv.org/pdf/2609.21273)), but it was not read.

---

## 4. Symmetric layer for small frames: AEAD choice, tag length, nonce, replay, metadata

### Takeaway
For LoRa the practical choices are AES-256-CCM (as Meshtastic does) or AES-256-GCM. Ascon-AEAD128 (NIST SP 800-232, August 2025) has only a 128-bit key, which is enough against Grover in most analyses, but 256-bit AES is the conservative choice for the PQ stance. The tag should be 8 B for data on a slow link (online forgery attempts are rate-limited by airtime itself) and 16 B for handshakes and control. The nonce is node ID ‖ boot counter ‖ message counter, so no per-message flash writes are needed.

### Cited Findings
- Ascon-AEAD128 (SP 800-232, published August 13, 2025): 128-bit key, 128-bit nonce, 128-bit tag. Truncated 64/32-bit tags appear in IETF draft-ochkas-cose-ascon as "Ascon-AEAD128/64" and "/32" (the latter "Filter Only"). Whether SP 800-232 itself defines truncation was not confirmed. — [NIST news: SP 800-232](https://csrc.nist.gov/news/2025/nist-publishes-sp-800-232); [draft-ochkas-cose-ascon-03](https://datatracker.ietf.org/doc/html/draft-ochkas-cose-ascon-03); [Rust ascon128 implementation](https://docs.rs/crate/rscrypto/0.1.1/source/src/aead/ascon128.rs)
- Meshtastic DMs: AES-256-CCM with an 8 B tag and a 4 B random extra nonce. Channel AEAD mode: AES-CCM with a 12 B tag; AD = sender + destination node numbers; hop fields are excluded from AD because relays change them. — [Meshtastic encryption technical](https://meshtastic.org/docs/development/reference/encryption-technical/)
- Meshtastic channel nonce = packetID(64) ‖ fromNode(32) ‖ blockCounter(32), deterministic and without a random component. — [Meshtastic encryption technical](https://meshtastic.org/docs/development/reference/encryption-technical/)
- MeshCore: a 2 B MAC gives a 1:65536 chance of accepting a forgery. — [eastmesh wiki](https://wiki.eastmesh.au/meshcore/encryption/)
- Reticulum: AES-CBC + HMAC-SHA256 (32 B) plus a 16 B IV, about 48 B+ of overhead per packet. — [@reticulum/core Link docs](https://jsr.io/@reticulum/core/doc/~/Link)
- AES-GCM: NIST SP 800-38D allows tags of 128, 120, 112, 104 and 96 bits, and 64 and 32 bits only with additional limits on the number of decryption attempts and message length (Appendix C). Truncated GCM tags degrade faster than CCM (forgery probability grows with message length). — [NIST SP 800-38D **[UNVERIFIED, not fetched]**](https://nvlpubs.nist.gov/nistpubs/Legacy/SP/nistspecialpublication800-38d.pdf)
- AES-CCM (RFC 3610): tag M ∈ {4,6,8,10,12,14,16} bytes and nonce 15−L bytes (13 B nonce with L = 2). — [RFC 3610 **[UNVERIFIED, not fetched]**](https://www.rfc-editor.org/rfc/rfc3610)
- ChaCha20-Poly1305 (RFC 8439): 32 B key, 12 B nonce, 16 B tag; truncation is not standardized. — [RFC 8439 **[UNVERIFIED, not fetched]**](https://www.rfc-editor.org/rfc/rfc8439)

### Inferences
- **Tag length:** on LoRa an attacker can make at most a few hundred forgery attempts per hour (around 92 frames/hour at 1% SF7, or about 924 at 10%). With an 8 B tag the chance of success per attempt is 2^-64, so 8 B is safe for data frames. A 4 B tag (2^-32) is risky over the device's lifetime. The 2 B tag in MeshCore is unacceptable. Handshake messages and the key-confirmation tag should use 16 B. CCM truncation is cleanly standardized; truncated GCM carries the SP 800-38D caveats. **Recommendation: AES-256-CCM with an 8 B tag for data and 16 B for handshakes, or AES-256-GCM with a 16 B tag if the bytes are available.** Ascon is an option for code size and side-channel resistance, but its 128-bit key needs justification in the PQ context.
- **Nonce** (deterministic, no RNG in the hot path): `nonce = sender_id(4) ‖ boot_counter(4) ‖ msg_counter(4)` (12 B for GCM/ChaCha, 13 B for CCM with an extra direction/type byte). Only msg_counter (2–4 B) needs to go on the air. sender_id is already in the header, and the receiver knows boot_counter from the session. With a fresh session key after every handshake (WireGuard style) nonce reuse after reboot is impossible, because the key is new. A boot counter in NVS is needed only for long-lived group or PSK keys, and it costs **one flash write per boot**, not per message. An alternative is to reserve counter blocks: write "counter + 1024" to NVS, and after reboot continue from the stored value.
- **Replay window:** a sliding window of 64 bits per (sender, session), as in WireGuard/IPsec, gives about 8 B of RAM per neighbour. Accept a counter only if it is greater than the maximum or inside the window and not seen before. A mesh with flooding naturally produces duplicates, so the replay window doubles as the dedup cache.
- **AD (associated data):** sender_id, target_id, type, msg_counter. The hop/TTL fields that relays modify go outside the AD, as in Meshtastic.
- **Metadata hiding:** the visible header is (sender, target, type, msg_id) at 6 B. Options: (a) **header encryption** with a separate group key (AES-ECB of one block, or an XOR mask from AES(k_hdr, ciphertext sample), as in QUIC header protection), so relays with the group key route while outsiders see noise. (b) Pseudonymous rotating IDs: id = trunc(HMAC(k_pair, epoch)). (c) Padding to fixed sizes (64/128/230 B) hides message length, at the cost of airtime. Padding costs airtime directly, so it is a trade-off. Inference, not checked against sources.

### Gaps
- SP 800-232, SP 800-38D and RFC 3610/8439 were not fetched in this session. The parameters come from background knowledge and secondary sources.
- No LoRa-specific study of AEAD tag truncation was found.

---

## 5. Robustness: fragmentation and reassembly with loss, DoS, state loss after reboot

### Takeaway
A PQ handshake of 8–21 fragments on a lossy link needs either per-fragment selective ACKs or erasure coding (Signal SPQR style), plus cheap pre-checks (a MAC/cookie keyed from a PSK or a pinned static key) before running decapsulation or reassembly. After a reboot, a new handshake (a new key) is cheaper and safer than persisting counters.

### Cited Findings
- SPQR: erasure-coded chunks are accepted in any order, and any sufficient subset reconstructs the message. This defeats selective chunk dropping and makes retransmission of specific chunks unnecessary. — [Signal blog: SPQR](https://signal.org/blog/spqr/)
- Incremental ML-KEM (64 B header EK1 = seed + H(EK)) lets the receiver start encapsulating before the full key arrives. — [Signal blog: SPQR](https://signal.org/blog/spqr/); [ML-KEM Braid spec](https://signal.org/docs/specifications/mlkembraid/)
- IETF draft on PQC key fragmentation for low-power protocols. — [draft-rfcxml-pqc-key-fragmentation-00](https://datatracker.ietf.org/doc/draft-rfcxml-pqc-key-fragmentation/)
- Energy and airtime: PQ handshakes over BLE/802.15.4 cause heavy fragmentation and extended radio-on time. — [arXiv:2602.18708](https://arxiv.org/html/2602.18708v1)
- Meshtastic lesson: silent fallback to a weaker mode (no `pki_encrypted` flag → CTR) allowed forgery. — [GHSA-377p-prwp-4hwf](https://github.com/meshtastic/firmware/security/advisories/GHSA-377p-prwp-4hwf)
- Meshtastic admin sessions use an 8 B session passkey with a 300 s lifetime, reissued after 150 s. — [Meshtastic encryption technical](https://meshtastic.org/docs/development/reference/encryption-technical/)
- WireGuard DoS protection: mac1 (keyed with the hash of the responder's static public key, so it can be checked without a DH) and mac2 (a cookie under load). **[UNVERIFIED, whitepaper not fetched]** — [WireGuard whitepaper](https://www.wireguard.com/papers/wireguard.pdf)

### Inferences
- **Fragmentation protocol** (proposal): each handshake fragment carries hs_id (2 B), idx/total (1 B), and a per-fragment MAC truncated to 4–8 B, keyed from H(responder static pk ‖ PSK), WireGuard mac1 style. The MAC lets a node reject spoofed fragments **before** buffering. The receiver sends a single SACK (a bitmap of up to 32 fragments, 4 B) after a timeout or after the last fragment. The sender repeats only the missing ones (as the existing 3 retries per message, but at fragment level). Option: use systematic RS or fountain coding (for example k = 5 data + 2 parity fragments for ML-KEM-768 ct), so that losing any 2 of 7 needs no round trip. At p = 10% the probability that at least 5 of 7 arrive is about 0.97, against (0.9)^5 ≈ 0.59 for 5 plain fragments. That is my own estimate from the binomial distribution.
- **Cheap checks before expensive ones:** (1) is the sender in the pinned list? (2) does the fragment MAC verify? (3) rate limit: at most one in-progress handshake per peer, and globally at most K reassembly buffers, each about 2.3–4.6 KB of RAM. (4) Run ML-KEM decapsulation only after the whole handshake message is assembled and authenticated. ML-KEM decapsulation is cheaper than signature verification, but the expensive part on LoRa is airtime and RAM, not CPU. (5) Under load the responder answers with a cookie (≈ 16 B) instead of continuing.
- **Two radios:** fragments can be striped over both radios (on different frequencies or SFs) to halve the handshake time and raise resilience to narrowband interference. Fragment numbering should be global, not per radio.
- **State loss after reboot:**
  - Pairwise sessions: never persist session keys or counters. After reboot, a new handshake (new randomness gives new keys, so there is no nonce-reuse risk). Peers detect the reboot from a failed AEAD or from a new hs_id. Cost: one handshake (8–21 fragments).
  - Long-lived keys (group PSK, pinned keys): the nonce includes a boot_counter from NVS, incremented once per boot (1 write per boot). ESP32 NVS does wear leveling, so even 10^4–10^5 reboots stay within the flash endurance budget. This is an inference: check flash endurance for the specific module.
  - Receivers' replay windows across a peer's reboot: when boot_counter changes, the window resets; a reduced boot_counter is rejected.
- **Rekey intervals** (proposal): pairwise PQ handshake every 24 h, or after 2^16 messages, or after reboot. A cheap symmetric ratchet (HKDF over chain_key) on every message or every N messages gives FS inside the session. The group key is rotated when a member is removed (distributed by KEM ciphertexts to each member: N × 768–1088 B).
- **Do not do:** an "unauthenticated small DH + AES-CBC without MAC" (as in the old prototype) is vulnerable to MITM and to padding-oracle and bit-flipping attacks. Implicit fallback to an unencrypted mode (the Meshtastic CVE lesson) must be forbidden: one protocol version per session, and the version and mode go into the AD and transcript.

### Gaps
- No measured LoRa-specific studies of PQ handshake fragmentation with real loss (PDR) were found. The figures above are analytical.
- The WireGuard whitepaper (mac1/mac2/cookie) and specific NVS endurance figures for the ESP32-C6 were not checked in this session.
