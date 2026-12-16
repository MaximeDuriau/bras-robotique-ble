# tests/

Tests unitaires **sur PC** du code indépendant du matériel (`firmware/common/`, puis PID, rampe, machine à états, détection des défauts).

- **Framework** : Unity, lancé via Ceedling ou CMake (à décider pendant la mise en place).
- **Premiers cas** : les vecteurs de test de la [doc 03 § 9](../docs/03-protocole-uart.md#9-vecteurs-de-test) (CRC-16, COBS, trame complète).
- **Objectif** : au moins 80 % de couverture sur ces modules (EL-04), avec un lancement automatique à chaque push (EL-05).
