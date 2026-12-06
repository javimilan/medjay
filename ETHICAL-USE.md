# Ethical use

MedJay exists to bring first aid to wounded people faster than anyone can reach them on foot. This document states what the project is for, what it must never be used for, and what it is not. It applies to the code, the designs and the documentation in this repository. It does not change the [Apache License 2.0](LICENSE); it records the intent of the authors and the conditions under which we accept contributions.

## Purpose

- **Humanitarian and defensive medical use only.** The drone carries a medical kit to a casualty: tourniquets, haemostatic dressings, an airway, chest seals, freeze-dried plasma and a blanket. Nothing else.
- **Every casualty counts.** When the casualty cannot be verified as the soldier who raised the alert, the drone enters a humanitarian mode and reports to the medical service instead of leaving. Medical care is not reserved for one side.
- **People stay in control.** The command post can veto every launch, a medic confirms the kit, a captured monitor can be revoked in flight, and only a medic's signature can loosen a tourniquet. Every decision is recorded in a tamper-evident black box.

## Not permitted

We will not accept contributions, and we ask users not to build derivatives, that:

- add weapons, payloads that cause harm, or any capability to strike, mark or designate targets;
- use the casualty search (thermal camera, UWB beacon, alert decryption) to locate, track or target people for any purpose other than giving them medical care;
- use the medical role of the drone as cover for military operations, which would endanger real medical services;
- collect or transmit imagery of the surroundings; the thermal camera is limited to under 9 Hz, works only in the last metres and its video is not transmitted;
- display the **red cross**, red crescent or red crystal emblems, or imitate them. These emblems are protected by the Geneva Conventions and their Additional Protocols; using them without authorisation is a misuse, and on a military platform it can be a violation of international humanitarian law. The MedJay logo deliberately contains no cross.

## Not a medical device

- MedJay is a **hackathon concept**. It is not a certified medical device under any regulation (for example EU MDR 2017/745 or FDA rules) and has not been clinically evaluated.
- The vital-sign models, the triage logic and the tourniquet model are simplified and still need review by medical professionals.
- The drone has not been built or flown. Range, speed and endurance figures are design estimates.
- Do not use any part of this repository to diagnose or treat a real patient.

## Applicable law

Anyone who builds on this work is responsible for complying with the law that applies to them, including international humanitarian law, aviation rules for unmanned aircraft, export control rules for dual-use items, radio spectrum rules, and medical device and data protection law.

## Reporting misuse

If you see this work used against these principles, please contact the maintainers privately through <https://github.com/javimilan/medjay/security/advisories/new>.
