# bicoqueEVSE - notes pour Claude

Firmware ESP8266 (NodeMCU) qui pilote une borne simpleEVSE en Modbus, avec ecran LCD, bouton, WiFi, API HTTP.
Le README decrit le materiel, le cablage, l'API et le fonctionnement : le lire en premier. Ce fichier ne contient que ce qui sert a travailler sur le projet.

L'utilisateur est francophone ; README et commentaires utilisateur sont en francais sans accents, le code et les messages de commit en anglais.

## Fichiers

- `bicoqueEVSE.ino` : tout le firmware. `lib/storage.h` : fichiers SPIFFS.
- `web/index.html`, `web/config.html`, `web/style.css` : seule copie des pages. Elles ne sont plus dans le firmware.
- `bicoqueEVSE.ino.nodemcu.bin` : binaire publie, a regenerer a chaque version.

## Compiler

- Carte `esp8266:esp8266:nodemcuv2`, core ESP8266 **2.7.4** uniquement (le code utilise des API supprimees en 3.0).
- Libs : ArduinoJson 6.21.5 (pas la 7), NTPClient, LiquidCrystal I2C, et les dossiers `ModBusMaster232` **et** `SoftwareSerial` du depot Trialcommand/ESP8266-Modbus-RTU-Master, non modifies. Ne pas utiliser le SoftwareSerial du core : la lib Modbus a besoin de celui-la.
- Le sketch doit etre dans un dossier nomme `bicoqueEVSE` : copier `bicoqueEVSE.ino` et `lib/` dans un dossier temporaire avant de compiler, pour ne pas polluer le depot.
- Le binaire sort sous le nom `bicoqueEVSE.ino.bin` ; le copier en `bicoqueEVSE.ino.nodemcu.bin`.
- Il n'y a pas de tests : la seule verification locale est la compilation. Le reste se verifie sur une borne.

## Publier

- **Pousser le binaire sur `master` revient a deployer** : les bornes interrogent le serveur de mise a jour au demarrage et toutes les heures, et se reflashent seules. Toujours demander avant de pousser.
- A chaque version : changer `SOFT_VERSION` et `SOFT_DATE`, recompiler, remplacer le binaire, commiter le tout ensemble.
- Si `web/` change : les fichiers doivent etre deposes sur le serveur (`esp.bicoque.com/bicoqueEVSE/web/`, fait a la main par l'utilisateur avec wget depuis GitHub) **avant** que les bornes passent a la nouvelle version, car elles retelechargent les pages au changement de version. Sinon, appeler `/fs/webupdate` sur la borne.

## Intervenir sur une borne

- Lecture sans risque : `/jsonInfo`, `/api/status`, `/api/config`, `/fs/dir?directory=/`, `/fs/read?file=...`.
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
- Ecriture des fichiers : toujours passer par `storageWrite()` (fichier temporaire puis remplacement).

## Reste a faire

Voir "Limites connues" dans le README. L'utilisateur a explicitement repousse l'ajout d'un mot de passe (point d'acces et routes d'ecriture) : ne pas l'ajouter sans qu'il le demande.
