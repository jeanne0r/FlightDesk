# Câblage audio Waveshare 2.8C (câblage v2, firmware non testé)

Tout passe par le connecteur 12 broches J9. Ordre sérigraphié, de gauche à droite :
`GP0 GND RXD TXD SDA SCL 3V3 GND D+ D- 5V GND`.

| Signal | GPIO | Broche J9 | INMP441 | MAX98357A |
|---|---:|---|---|---|
| BCLK | 19 | D- | SCK | BCLK |
| LRCLK | 20 | D+ | WS | LRC |
| Vers l'ampli | 43 | TXD | – | DIN |
| Depuis le micro | 44 | RXD | SD | – |
| 3,3 V | – | 3V3 | VDD | – |
| 5 V | – | 5V | – | Vin |
| Masse | – | GND | GND, L/R | GND |

GP0, SDA et SCL : non utilisés (isoler chaque fil séparément).
GAIN et SD de l'ampli restent libres. Haut-parleur uniquement entre + et - du bornier.

## Pourquoi pas GPIO0 (câblage v1 abandonné)

C23 (1 µF) est relié à IO0 pour le circuit de programmation automatique. Temps de montée
mesuré : ~22 µs, pour un bit I2S de 0,98 µs à 16 kHz × 64. Résultat : grésillement.

## Alimentation : règles importantes

La carte a deux ports USB-C :

- **USB** : relié à GPIO19/20, donc à BCLK/LRCLK. Alimenter uniquement avec un câble
  **charge seule** (sans fils de données). Jamais avec un câble data branché à un PC ou à
  un chargeur (certains chargeurs relient D+ et D-, ce qui court-circuiterait BCLK et LRCLK).
  Indice : `/status` → `audio.clock_lines`. « reliees » n'est un défaut que si le son est mauvais.
- **UART** : passe par le CH343P. Quand il est branché, l'aiguillage U10 (FSUSB42) relie
  l'UART0 de l'ESP au CH343 et déconnecte TXD/RXD de J9 : l'audio est muet, sans risque.
  À réserver au flash par câble (hypothèse : SEL dérivé de ce port, non vérifié sur le schéma).
- Batterie seule : l'écran marche, mais pas le son (constaté le 23.12.2026, cause non
  recherchée ; la broche 5V de J9 n'est peut-être pas alimentée sur batterie).

Grésillement ou silence : vérifier d'abord la prise J9. Le 23.12.2026, des broches pliées
dans le connecteur mettaient D+ et D- en contact, par moments puis en permanence.

## Démarrage

L'audio reste désactivé tant que le câblage v2 n'est pas confirmé sur
`http://<ip>:8081/audio` (bouton jaune). Avec l'ancien câblage (micro sur TXD), l'ESP et
le micro piloteraient GPIO43 en même temps. Après confirmation, l'écran redémarre et l'audio
démarre 15 s après le boot (fenêtre OTA en cas de plantage). Le port série se ferme alors.

## Test

Page `/audio` : bip, carillon, écho 3 s (gain auto calculé sur la voix), mesure du micro, volume
(25 % par défaut, enregistré en NVS). `/status` contient `git` (commit flashé) et `audio`.

## Notes historiques

## Important

Les GPIO restent volontairement à `-1` dans `firmware/include/board_pins.h`.

Avant tout branchement, relever le brochage exact dans l'exemple officiel
Waveshare livré pour la révision de la carte reçue. Les modules intégrés
peuvent déjà utiliser plusieurs GPIO.

La carte reçue expose au moins un bus I2C documenté :

| Signal | GPIO |
|---|---:|
| I2C SCL | 7 |
| I2C SDA | 15 |

Ce bus est utilisé pour le bring-up et les périphériques I2C. Ne pas y brancher
les signaux I2S audio.

## INMP441

| INMP441 | Connexion |
|---|---|
| VDD | 3,3 V |
| GND | GND |
| SCK | I2S BCLK validé |
| WS | I2S LRCLK validé |
| SD | I2S MIC DIN validé |
| L/R | GND pour canal gauche |

## MAX98357A

| MAX98357A | Connexion |
|---|---|
| VIN | 5 V |
| GND | GND |
| BCLK | même I2S BCLK |
| LRC | même I2S LRCLK |
| DIN | I2S SPK DOUT validé |
| SPK+ / SPK- | haut-parleur 4 Ω / 3 W |

Ne jamais relier une sortie du haut-parleur à la masse.

## Ordre de montage

1. Flasher le firmware bring-up Waveshare et confirmer le boot série.
2. Confirmer le scan I2C sur GPIO7/GPIO15.
3. Importer l'initialisation écran/tactile officielle Waveshare.
4. Identifier les GPIO libres après écran, tactile, SD, IMU, RTC et buzzer.
5. Choisir les trois lignes I2S partagées `BCLK`, `LRCLK`, `MIC DIN` et la
   sortie `SPK DOUT`.
6. Brancher seulement l'INMP441 et valider l'enregistrement.
7. Brancher ensuite le MAX98357A et le haut-parleur.
8. Activer Gemini audio en dernier.
