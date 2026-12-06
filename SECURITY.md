# Security policy

MedJay is a research and hackathon prototype. It has not flown and must not be used to treat real patients. We still want to hear about security problems, because the design (signed alerts, a medic's signature to loosen a tourniquet, a tamper-evident black box) is meant to be a reference for real systems.

## Supported versions

| Version | Supported |
|---|---|
| `main` branch | yes |
| anything else | no |

## Reporting a vulnerability

Please **do not open a public issue**. Report privately through GitHub:

1. Go to <https://github.com/javimilan/medjay/security/advisories/new>.
2. Describe the problem, the affected files, how to reproduce it and the impact you expect.

We aim to acknowledge reports within 7 days. This is a volunteer team, so fixes may take longer; we will keep you informed and credit you in the advisory unless you prefer otherwise.

## Scope

In scope:

- The alert format and its verification: forgery, replay, decryption without the key, revocation bypass ([`software/src/aviso.c`](software/src/aviso.c)).
- Authorisation to loosen the tourniquet ([`software/src/torniquete.c`](software/src/torniquete.c)) and the ground station commands ([`software/qnx/estacion.c`](software/qnx/estacion.c), [`estacion/servidor.py`](estacion/servidor.py)).
- The black box hash chain ([`software/src/registro.c`](software/src/registro.c)).
- The UWB beacon challenge ([`software/src/buscador.c`](software/src/buscador.c)).
- MAVLink parsing and the `/dev/pixhawk` resource manager: crashes or hangs from malformed frames ([`software/src/mavlink.c`](software/src/mavlink.c), [`software/qnx/pixhawk.c`](software/qnx/pixhawk.c)).
- Message handling between QNX processes ([`software/src/bus_qnx.c`](software/src/bus_qnx.c)).

Known limitations, not vulnerabilities:

- **The keys in [`software/src/claves.c`](software/src/claves.c) are public demo keys.** They are fixed so that the tests give the same result every time. A real system would keep keys in a secure element and rotate them.
- Signatures are truncated HMAC-SHA256: 4 bytes in the 20-byte LoRa alert and 8 bytes for the beacon and the medic authorisation. The alert relies on its non-repeating counter against replay. This is a deliberate trade-off for air time.
- QNX security policies (`secpol`) are not applied yet; any process in the image can open any channel.
- The ground station bridge listens on `127.0.0.1` only and has no authentication. It is a development tool.
- The website in `web/` is static and holds no user data.
