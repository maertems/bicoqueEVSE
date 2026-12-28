# bicoqueEVSE - notes pour Claude

Firmware ESP8266 (NodeMCU) qui pilote une borne simpleEVSE en Modbus, avec ecran LCD, bouton, WiFi, API HTTP.
Le README (`README.md` / `README.fr.md`) decrit le materiel, le cablage, l'API et le fonctionnement : le lire en premier. Ce fichier ne contient que ce qui sert a travailler sur le projet.

L'utilisateur est francophone. Le README existe en deux langues a tenir synchronisees : `README.md` (anglais, celui qu'affiche GitHub) et `README.fr.md` (francais sans accents). Toute modification de l'un doit etre reportee dans l'autre. Le code et les messages de commit sont en anglais.

## Fichiers

- `bicoqueEVSE.ino` : tout le firmware. `lib/storage.h` : fichiers SPIFFS.
- `lib/wifi.h` : pile WiFi, commune avec les autres firmwares bicoque (bicoqueTeleinfo). Le fichier doit rester identique dans chaque depot : toute correction se fait ici puis se recopie, en changeant `WIFI_STACK_VERSION`. Ce qui est propre a la borne (affichage LCD, pages web) passe par `wifiEventHandler` dans le `.ino`.
- `web/index.html`, `web/config.html`, `web/style.css` : seule copie des pages. Elles ne sont plus dans le firmware.
- `bicoqueEVSE.ino.nodemcu.bin` : binaire publie, a regenerer a chaque version.

## Compiler

- Carte `esp8266:esp8266:nodemcuv2`, core ESP8266 **2.7.4** uniquement (le code utilise des API supprimees en 3.0).
- Libs : ArduinoJson 6.21.5 (pas la 7), NTPClient, LiquidCrystal I2C, et les dossiers `ModBusMaster232` **et** `SoftwareSerial` du depot Trialcommand/ESP8266-Modbus-RTU-Master, non modifies. Ne pas utiliser le SoftwareSerial du core : la lib Modbus a besoin de celui-la.
- Le sketch doit etre dans un dossier nomme `bicoqueEVSE` : copier `bicoqueEVSE.ino` et `lib/` dans un dossier temporaire avant de compiler, pour ne pas polluer le depot.
- Le binaire sort sous le nom `bicoqueEVSE.ino.bin` ; le copier en `bicoqueEVSE.ino.nodemcu.bin`.
- Il n'y a pas de tests : la seule verification locale est la compilation. Le reste se verifie sur une borne.
- Le depot est sous licence GPL v3 (fichier `LICENSE`).

## Publier

- **Pousser le binaire sur `master` revient a deployer** : les bornes interrogent le serveur de mise a jour au demarrage et toutes les heures, et se reflashent seules. Toujours demander avant de pousser.
- A chaque version : changer `SOFT_VERSION` et `SOFT_DATE`, recompiler, remplacer le binaire, commiter le tout ensemble.
- Pour essayer un binaire sans pousser : le compiler, le servir en HTTP sur le reseau local (`python3 -m http.server` dans un dossier ne contenant que le binaire), l'utilisateur le recupere et le depose sur son serveur de mise a jour, puis on redemarre la borne visee. Il faut quand meme changer `SOFT_VERSION`, sinon la borne ne se met pas a jour.
- Si `web/` change : les fichiers doivent etre deposes sur le serveur (`esp.bicoque.com/bicoqueEVSE/web/`, fait a la main par l'utilisateur avec wget depuis GitHub) **avant** que les bornes passent a la nouvelle version, car elles retelechargent les pages au changement de version. Sinon, appeler `/fs/webupdate` sur la borne.

## Intervenir sur une borne

- Lecture sans risque : `/jsonInfo`, `/api/status`, `/api/config`, `/fs/dir?directory=/`, `/fs/read?file=...`.
- `/lcdtest` : diagnostic de l'ecran (tirage des lignes I2C, scan, texte de test). Bloque la borne environ 30 s et reinitialise l'ecran : hors charge seulement. Le rapport est en francais.
- `/api/config` et `/fs/config` renvoient les mots de passe WiFi en clair : les masquer a l'affichage.
- Avant un `/reboot` ou une ecriture : verifier dans `/jsonInfo` que `status` est inferieur a 3 (pas de charge en cours).
- Apres une mise a jour : relire version, statut, limites, compteurs et config, et comparer avec avant.
- `/write`, `/fs/del`, `/reboot`, `/fs/download`, `/fs/webupdate` agissent sur une borne reelle : seulement sur demande.

## Pieges

- Noms de fichiers SPIFFS : 31 caracteres maximum, chemin compris.
- Les chaines constantes sont en flash (`F("...")`, `PROGMEM`) : garder cette habitude, la RAM est limitee.
- `evseWrite()` relit le statut de l'EVSE ; `loop()` compare avec `evseStatusLast`, pas avec une copie locale, pour ne pas rater un changement d'etat.
- Les durees de consommation utilisent `millis()`, pas l'heure NTP (qui saute au retour du WiFi).
- `wifiCheck()` ne doit jamais bloquer : scan asynchrone toutes les 30 s.
- Le Modbus est en SoftwareSerial sur D7/D8 ; le port serie materiel ne sert qu'au debug.
- Ecran LCD : I2C a l'adresse `0x27`, SDA sur D2, SCL sur D1 (constantes `LCD_ADDR`, `LCD_PIN_SDA`, `LCD_PIN_SCL`). Un ecran retroeclaire mais vide est d'abord un probleme de cablage : lancer `/lcdtest` avant de chercher dans le code.
- Il n'y a pas de liaison serie accessible sur les bornes installees : tout diagnostic passe par HTTP ou par le journal distant (`logger()` vers `log.php`).
- Ecriture des fichiers : toujours passer par `storageWrite()` (fichier temporaire puis remplacement).

## Reste a faire

Voir "Limites connues" dans le README. L'utilisateur a explicitement repousse l'ajout d'un mot de passe (point d'acces et routes d'ecriture) : ne pas l'ajouter sans qu'il le demande.
