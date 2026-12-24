# FlightDesk pour Waveshare ESP32-S3 Touch LCD 2.8C

Cette cible pilote le panneau rond 480 × 480 directement : initialisation du
ST7701 par SPI, transfert des pixels par le bus RGB 16 bits et tactile GT911
par I2C. Le port série est réservé aux diagnostics. La cible est le modèle
Waveshare 2.8C, SKU 29086, avec 16 Mo de flash et 8 Mo de PSRAM.

## Interface

Le radar charge la carte OpenStreetMap et les avions en direct. Le trafic est
actualisé environ toutes les 10 secondes. Après une panne des fournisseurs,
le radar attend 30 secondes avant le prochain essai. Les positions expirent
après 45 secondes, âge du relevé fourni par la source inclus. Un fournisseur qui indique une limitation est mis en pause.
Entre deux relevés, les avions hors suivi avancent à l'écran selon leur cap et
leur vitesse. Les symboles distinguent les hélicoptères et plusieurs tailles
d'avion.

- Touche un avion puis **SUIVRE** pour recentrer le radar et tracer ses
  96 dernières positions reçues. Touche le bandeau du vol pour quitter le suivi.
  Un glissement arrête aussi le suivi. **HOME** efface le tracé et revient au NPA.
- La fiche affiche le départ et l'arrivée lorsque connus. Touche la photo
  pour l'agrandir. La carte et les images sont chargées par Wi-Fi.
- **RÉGL** permet de saisir un NPA, modifier le rayon et régler la luminosité.
- **DÉTAILS** et **GAG** affichent du texte que l'on peut faire défiler. Les gags
  viennent de Gemini avec une réserve locale en cas de panne. Leur historique évite les répétitions et survit au redémarrage.
  Le niveau se choisit en haut de **GAG** : **DOUX** (par défaut), **MODÉRÉ**, **TRASH** ou **COCHON**.
  En changer lance aussitôt un nouveau gag.
- **IA** ouvre le micro directement. Gemini garde les huit derniers
  échanges en mémoire pendant la session. Il utilise les nombres vaudois ou français,
  selon **RÉGL → AVANCÉ**.

La barre du radar se masque après 8 secondes. Le premier toucher la fait
réapparaître sans sélectionner un avion. **RÉGL → AVANCÉ** permet de la garder
visible, de régler le volume et de choisir la voix homme ou femme.

Après confirmation manuelle du câblage et démarrage de l’I2S, le micro de
la fiche avion ou l’ouverture de la fenêtre IA lance une conversation : il attend une phrase,
s’arrête après une seconde de silence (12 s au plus) et se rallume après chaque
réponse. Un deuxième appui, ou RETOUR, le coupe. Il se met en pause après
deux minutes sans parole. Rien n’est envoyé tant que personne ne parle.
La question audio est envoyée à Gemini avec le contexte du radar et les
échanges précédents. La fiche cible le vol choisi et la commande IA du
radar utilise le vol suivi. Sans matériel audio, **ÉCRIRE** remplace le micro.

Gemini lit les réponses, anecdotes et gags. **ÉCOUTER** relance la lecture
des anecdotes. **STOP** interrompt la lecture. Les indications
colorées sur l’écran signalent l’écoute, la préparation et la lecture.
Le firmware ne pilote pas les LED internes propres à la Ball. La synthèse
vocale conserve les accents et suit le choix **VAUDOIS** ou **FRANÇAIS**. L’audio arrive en
flux à 24 kHz, est converti à 16 kHz et se lit pendant le téléchargement.

**RÉGL → AVANCÉ → ROTATION** tourne l’écran au degré près, tactile compris.
Hors 0°, l’affichage est plus lent. Secours : `http://<ip>:8081/display/rotation?deg=0`.

**VEILLE 5 MIN** éteint l’écran après cinq minutes sans toucher ni parole, arrête
les téléchargements et ralentit le Wi-Fi et le processeur. Le premier toucher rallume
sans rien sélectionner. La carte reste sous tension : ce n’est pas un arrêt complet.
Commande de test : `/display/sleep?on=1` ou `on=0`.

**MUSIQUE** joue quatre webradios de Blasmusik (laut.fm), avec le titre en cours. La musique
continue sur le radar, s’arrête quand l’IA ou la voix parle, et l’écran reste allumé pendant
la lecture. Décodeur : minimp3 (domaine public, `include/minimp3.h`), adapté en mono.
Commande à distance : `/music?do=play&n=0..3` et `/music?do=stop`.

**Prononciation** : la page `http://<ip>:8081/mots` contient une ligne par mot, par exemple
`Payerne = paye air ne`, et permet d’écouter une phrase d’essai. Seule la voix s’en sert.

**Batterie** : le pourcentage s’affiche dans **RÉGL → LIEU**, et en bas du radar sous
15 %, et dans **RÉGL → INFO** avec la tension (GPIO4). C’est une estimation : elle est trop
haute pendant la charge.

**ALERTES** signale par un bandeau de 15 secondes un code d’urgence 7500, 7600 ou 7700
sur tout le radar, et un appareil militaire ou rare à moins de 50 km de la maison. Les
hélicoptères ordinaires ne sont pas signalés. Toucher le bandeau ouvre la fiche. Un appareil n’alerte
qu’une fois par heure. Le carillon se tait de 22 h à 7 h. L’alerte attend que le radar
soit affiché et libre, se limite au rayon choisi et ne fonctionne pas en veille.

**NUIT 22 H - 7 H** passe à une luminosité et un volume de nuit (10 % et 5 % au départ).
Pendant la nuit, **RÉGL** affiche et règle ces valeurs-là, sans toucher à celles du jour.

**PROPRIÉTAIRE** ouvre le clavier. Le nom s’affiche au démarrage et dans **RÉGL → INFO**.
Il est envoyé à Gemini, qui l’emploie environ deux fois sur trois dans les gags, les
réponses et les détails. Si Gemini l’oublie,
la carte l’ajoute elle-même. Sans nom enregistré, rien n’est envoyé.

La carte utilise les données [OpenStreetMap](https://www.openstreetmap.org/copyright),
distribuées sous licence ODbL. Le crédit s’affiche au démarrage et dans **RÉGL → INFO**. Le trafic provient dans l'ordre d'[adsb.fi](https://adsb.fi/),
d'adsb.lol et d'Airplanes.live.

## Configuration Gemini

Depuis l'écran, ouvrir **RÉGL → WI-FI ET IA**, puis scanner le QR code.
Un second QR code ouvre la page une fois le téléphone relié à la carte. Sans
Wi-Fi, cet écran s’affiche tout seul. Se connecter au réseau
`FlightDesk-Setup` avec le mot de passe affiché, puis ouvrir
`http://192.168.4.1/ai` sur le téléphone. Si le téléphone est déjà sur le
même Wi-Fi que l'écran, son adresse locale fonctionne aussi une fois cet écran
ouvert (par exemple `http://192.168.1.159/ai`). La clé API est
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
- Au démarrage de l'audio, `/status` → `audio.clock_lines` indique si GPIO19/20 sont libres.
  « BCLK et LRCLK reliees » : broches pliées dans la prise J9 (cas rencontré), pont entre
  fils, ou câble USB qui relie D+ et D-. Indice seulement : le son peut être bon quand même
  (mesuré le 24.12.2026 sur chargeur). À regarder si le son grésille ou manque.
- Micro : gain calculé sur les passages parlés (`audio.speech_dbfs`, `audio.echo_gain`),
  sans amplifier le silence.
- `/audio/lines` refait cette mesure sans redémarrer.
- Diagnostic : `/audio/loopback?f=1000&ms=1000` joue une note en enregistrant le micro, puis
  `/audio/capture` rend le PCM brut (16 bits, 16 kHz). `/audio/drive?clk=0..3&data=0..3`
  règle la force des sorties jusqu'au redémarrage. `/audio/voice` lit une phrase fixe par
  Gemini (un appel API).
- `/status` contient `git` (commit compilé) pour vérifier quel firmware tourne.
- `-DFLIGHTDESK_AUDIO=0` désactive l'audio et garde le port série.

## Voyage

Sous la barre du radar, **SURPRISE** part vers un aéroport au hasard et **VOYAGE** ouvre la carte du monde : toucher une région
l'agrandit, puis toucher un aéroport ou n'importe quel lieu y déplace le radar. Le nom et l'heure
locale s'affichent en haut. **HOME** ramène à la maison, un redémarrage aussi.
**RÉGL → LIEU** contient la batterie, la maison, le code postal et quatre aéroports très fréquentés.

La carte et la liste des aéroports viennent de `tools/generate_world.py` (Natural Earth et
OurAirports, domaine public). L'heure n'est pas affichée quand la règle d'été est particulière.
La couverture dépend des récepteurs bénévoles : bonne en Europe et en Amérique du Nord, partielle ailleurs.

## Sons et arrêt

Jingles de démarrage et d'arrêt et alarme sont des compositions originales, calculées par
`include/jingles.h`. Au démarrage, la voix dit ensuite
« Salut » et le nom du propriétaire. L'alarme sonne plus longtemps pour un code 7500, 7600 ou 7700.

**RÉGL → ÉTEINDRE** met la carte en sommeil : écran, Wi-Fi et processeur à l'arrêt. Elle se rallume
quand la charge démarre (saut de tension de la batterie) ou avec un doigt gardé 3 s sur l'écran.
Seul l'interrupteur de la batterie coupe vraiment le courant.
`/power?do=off&test=20` éteint puis rallume au bout de 20 s.

## Réglages depuis un téléphone

**RÉGL → QR CODE** ouvre `http://<ip>:8081` sur un téléphone du même Wi-Fi : nom, code postal, rayon,
alertes, luminosité et volume de jour et de nuit, rotation, veille, voix, gags et prononciation.
Chaque changement est appliqué tout de suite. La page n'a pas de mot de passe : toute personne sur le
Wi-Fi peut l'ouvrir. Le Wi-Fi et la clé Gemini restent dans **RÉGL → WI-FI ET IA**.

## Suivi d'un avion

Toucher un avion puis **SUIVRE**. L'avion glisse sur la carte ; elle se recentre seulement quand il
approche du bord, avec plus de place devant lui (`include/follow.h`). Sans nouvelle position, il
continue sur sa lancée : signal faible après 25 s, perdu après 60 s, retour à la maison après 2 min.

## Journal, plantages et retour arrière

Pages du port 8081, sans mot de passe : à réserver au réseau local.

- `/logs` : les derniers messages, et ceux d'avant le dernier redémarrage (perdus si le courant
  est coupé).
- `/crash` : le dernier plantage. `python3 tools/crash.py <ip>` le traduit en lignes de code,
  grâce aux `firmware.elf` gardés dans `.pio/elf` à chaque envoi.
- `/screen` : copie de l'écran (RGB565 brut, 480 x 480), refusée si le portail Wi-Fi est actif.
- `/tap?x=240&y=200` : simule un toucher ; avec `tox` et `toy`, un glissement.
- `/follow?hex=<hex>` suit un avion (sans `hex` : le plus rapide), `/follow?do=stop` arrête.
- Un firmware reçu par OTA est confirmé après une minute avec l'écran, le Wi-Fi et l'OTA actifs.
  S'il redémarre avant, l'ancien revient. **Ne pas couper le courant pendant cette minute.**
  `/status` : `firmware_pending`, `firmware_slot`, `firmware_rejected`.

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
