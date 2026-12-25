# Security policy of Cyber Link

## Current support status

Cyber Link (CL-433) is pre-release research software and has no supported secure release. Do
not deploy it for sensitive, safety-critical, or adversarial use.

## Reporting

Report vulnerabilities privately through GitHub **Security Advisories** for this
repository. Do not open a public issue containing exploit details, private keys,
credentials, device identifiers, or captured traffic.

## Secret handling

- Never commit real keys or credentials, including to private repositories.
- Use ignored local files for development secrets and unique per-device credentials.
- Assume any secret committed to Git is compromised: revoke/rotate it, then clean
  history. History rewriting is not a substitute for rotation.
- Enable GitHub secret scanning and push protection where the account plan permits.

## Known limitations

Messages and receipts are authenticated and protected against replay, and pairing needs a code that two
people compare. Still open: a four-digit PIN can be guessed from a copy of the flash unless the firmware is
built with `-EncryptStorage`; there is no secure boot; SOS is open and unauthenticated by design, and so are the search for a radio by its number and the nick in the answer; radio
metadata is visible; nobody outside the team has reviewed the cryptography, and this version has not run on
the boards yet.