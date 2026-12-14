# Monocypher 4.0.3

Unmodified copy of `src/monocypher.{c,h}` and
`src/optional/monocypher-ed25519.{c,h}` from the release archive
`monocypher-4.0.3.tar.gz` (GitHub release `4.0.3` of
`LoupVaillant/Monocypher`, 15 June 2026).

Archive SHA-256:
`8cc9bc341a66249016db9bd70e9142d8d0aef9945973744b1ac05dbc55d8ee66`

The firmware uses `crypto_ed25519_check` (RFC 8032 Ed25519) to verify
operator-signed OTA manifests. Licence: see `LICENCE.md` (2-clause BSD or
CC-0).
