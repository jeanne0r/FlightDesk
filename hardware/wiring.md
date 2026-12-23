# Câblage audio Waveshare 2.8C (validé sur la carte, firmware non testé)

Tout passe par le connecteur 12 broches. Ordre sérigraphié, de gauche à droite :
`GP0 GND RXD TXD SDA SCL 3V3 GND D+ D- 5V GND`.

| Signal | GPIO | Broche | INMP441 | MAX98357A |
|---|---:|---|---|---|
| BCLK | 19 | D- | SCK | BCLK |
| LRCLK | 20 | D+ | WS | LRC |
| Sortie haut-parleur | 0 | GP0 | – | DIN |
| Entrée micro | 43 | TXD | SD | – |
| 3,3 V | – | 3V3 | VDD | – |
| 5 V | – | 5V | – | Vin (tests USB ; batterie : prendre le + batterie) |
| Masse | – | GND | GND, L/R | GND |

GAIN et SD de l'ampli restent libres. Haut-parleur uniquement entre + et - du bornier.

Conséquences :

- l'USB natif (D+/D-) n'est plus disponible ; le Type-C passe par le CH343 et le flash reste possible ;
- GPIO43 (TXD) est l'entrée du micro : le port série se ferme quand l'audio démarre
  (15 s après le démarrage, pour garder une fenêtre OTA). Diagnostics ensuite via `http://<ip>:8081/status` ;
- GPIO0 est une broche de boot : l'entrée DIN de l'ampli ne la tire pas, le démarrage reste normal.
  Ne pas appuyer sur BOOT pendant une lecture ;
- RXD (GPIO44), SDA et SCL ne sont pas utilisés par l'audio.

## Test

Ouvrir `http://<ip-de-l-ecran>:8081/audio` sur le téléphone : bip, carillon, écho 3 s
(enregistre après le bip puis rejoue), mesure du micro et volume (enregistré en NVS).
Un carillon est joué au démarrage si l'ampli répond.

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
