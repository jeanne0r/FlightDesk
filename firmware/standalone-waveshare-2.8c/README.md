# FlightDesk pour Waveshare ESP32-S3 Touch LCD 2.8C

Cette cible pilote le panneau rond 480 × 480 directement : initialisation du
ST7701 par SPI, transfert des pixels par le bus RGB 16 bits et tactile GT911
par I2C. Le port série est réservé aux diagnostics. La cible est le modèle
Waveshare 2.8C, SKU 29086, avec 16 Mo de flash et 8 Mo de PSRAM.

## Interface

Le radar charge la carte OpenStreetMap et les avions en direct. Le trafic est
actualisé environ toutes les 10 secondes. Après une panne des fournisseurs,
la carte conserve les dernières positions et le radar attend 30 secondes avant
le prochain essai. Un fournisseur qui indique une limitation est mis en pause.
Entre deux relevés, les avions hors suivi avancent à l'écran selon leur cap et
leur vitesse. Les symboles distinguent les hélicoptères et plusieurs tailles
d'avion.

- Touche un avion puis **SUIVRE** pour recentrer le radar et tracer ses
  96 dernières positions reçues. Touche le bandeau du vol pour quitter le suivi.
  Un glissement arrête aussi le suivi. **HOME** efface le tracé et revient au NPA.
- La fiche affiche le départ et l'arrivée lorsque connus. Touche la photo
  pour l'agrandir. La carte et les images sont chargées par Wi-Fi.
- **RÉGL** permet de saisir un NPA, modifier le rayon et régler la luminosité.
  **PREFS** règle le ton des gags et le périmètre de l'assistant.
- **DÉTAILS** et **GAG** affichent du texte que l'on peut faire défiler. Les gags
  viennent de Gemini. Leur historique évite les répétitions et survit au redémarrage.
- **IA → ÉCRIRE** ouvre le clavier tactile. Gemini garde les six derniers
  échanges en mémoire pendant la session. Il utilise les nombres vaudois.
- **MÉTÉO** affiche les conditions locales et les prévisions sur trois jours.

La Waveshare 2.8C dispose d'un [buzzer](https://www.waveshare.com/wiki/ESP32-S3-Touch-LCD-2.8C#Buzzer).
La conversation est donc présentée à l'écran. Les commandes vocales, la
lecture parlée, le volume et les effets LED RGB concernent la Xiaozhi Ball.

La carte utilise les données [OpenStreetMap](https://www.openstreetmap.org/copyright),
distribuées sous licence ODbL. Le trafic provient dans l'ordre d'[adsb.fi](https://adsb.fi/),
d'adsb.lol et d'Airplanes.live.

## Configuration Gemini

Depuis l'écran, ouvrir **IA → CONFIG**. Se connecter au réseau
`FlightDesk-Setup` avec le mot de passe affiché, puis ouvrir
`http://192.168.4.1/ai` sur le téléphone. Si le téléphone est déjà sur le
même Wi-Fi que l'écran, l'adresse locale affichée sous celle du portail
fonctionne également (par exemple `http://192.168.1.159/ai`). La clé API est
enregistrée dans la
mémoire NVS de l'appareil, sans passer par le simulateur. Après enregistrement,
l'ESP32 appelle `gemini-3.5-flash-lite` pour vérifier l'accès au modèle. Le
bouton **TEST** relance cette vérification. La page et `/status` affichent le
résultat sans révéler la clé. Le certificat HTTPS de Gemini est vérifié avec
les racines Google Trust Services ; l'écran synchronise son horloge avant le
test. Le portail Wi-Fi dispose d'un mot de passe propre à chaque appareil.

## Audio (micro INMP441 + ampli MAX98357A)

Câblage, alimentation et règles de sécurité : voir
[`hardware/wiring.md`](../../hardware/wiring.md). Code dans `src/audio_io.cpp`.
I2S full-duplex à 16 kHz : GPIO19 (BCLK), GPIO20 (LRCLK), GPIO43 (vers l'ampli, J9 TXD),
GPIO44 (depuis le micro, J9 RXD).

- L'audio ne démarre qu'après confirmation du câblage sur `http://<ip>:8081/audio`.
- Il démarre 15 s après le boot ; après 3 plantages consécutifs, il est sauté jusqu'au
  prochain flash OTA.
- Alimenter par le port USB-C **USB** avec un câble charge seule. Le port **UART** coupe l'audio.
- `/status` contient `git` (commit compilé) pour vérifier quel firmware tourne.
- `-DFLIGHTDESK_AUDIO=0` désactive l'audio et garde le port série.

## Compilation et flash

```bash
cd firmware/standalone-waveshare-2.8c
cp include/secrets.example.h include/secrets.h
# Renseigner les identifiants Wi-Fi dans secrets.h, sans les publier.
pio run -e waveshare_2_8c_bringup
pio run -e waveshare_2_8c_bringup -t upload
pio device monitor
```

Le portail Wi-Fi local `FlightDesk-Setup` permet aussi de configurer le réseau
sur l'appareil. Son mot de passe apparaît sur l'écran après avoir touché
**RÉGL → WI-FI**. Si la connexion Wi-Fi est indisponible, le portail démarre
automatiquement. Le nouveau réseau est testé avant d’être enregistré. L'environnement `waveshare_2_8c_ota` peut ensuite servir aux
mises à jour OTA lorsque l'appareil est joignable sur le réseau local.

Pour contrôler un appareil sur le LAN sans exposer les identifiants Wi-Fi :
`http://<ip-de-l-ecran>:8081/status` renvoie l'état de l'écran, du trafic et
de la fiche sélectionnée.
