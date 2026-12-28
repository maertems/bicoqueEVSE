# bicoqueEVSE

[English](README.md) | **Français**

Controle local et distant d'une borne de recharge [simpleEVSE](https://www.evracing.cz/en/evse-wallbox/) via un ESP8266, avec ecran LCD, bouton physique et interface WiFi.

## Materiel necessaire

| Composant | Detail |
|-----------|--------|
| ESP8266 | NodeMCU recommande |
| Ecran LCD | 20x4 avec interface I2C (adresse 0x27) |
| Bouton poussoir | Controle local |
| Relais | Optionnel - reset hardware de l'EVSE |
| simpleEVSE | [evracing.cz](https://www.evracing.cz/en/evse-wallbox/) |

## Branchements

| Fonction | GPIO | Pin NodeMCU |
|----------|------|-------------|
| Bouton | GPIO12 | D6 |
| Relais | GPIO14 | D5 |
| I2C SDA (LCD) | GPIO4 | D2 |
| I2C SCL (LCD) | GPIO5 | D1 |
| Modbus TX (SoftwareSerial) | GPIO15 | D8 |
| Modbus RX (SoftwareSerial) | GPIO13 | D7 |

![Schema de cablage](docs/wiring.png)

Details du schema :

- **simpleEVSE** : `Tx` de l'EVSE vers `D7` (RX de l'ESP), `Rx` de l'EVSE vers `D8` (TX de l'ESP), et `GND` commun.
- **Ecran LCD I2C** : `SCL` sur `D1`, `SDA` sur `D2`, alimentation en 5 V sur `Vin` et `GND`.
- **Bouton** : entre `D6` et `GND` (resistance de tirage interne, actif a l'etat bas).
- **Relais** (optionnel) : alimente en `3V3` / `GND`, commande sur `D5`. Il coupe le fil pilote (CP) entre l'EVSE (borne `COM`) et la voiture (borne `NC`) pendant 1 s pour reinitialiser la liaison quand on reactive l'EVSE.
- Le port serie materiel (`TX`/`RX`, USB) reste libre pour les traces de debug a 115200 bauds.

## Fonctionnalites

- **Controle local** : demarrer/arreter la charge, regler l'amperage, activer l'autostart via le bouton et l'ecran LCD
- **Interface web** : dashboard complet accessible sur le reseau local (port 80)
- **API REST** : piloter la borne depuis n'importe quel client HTTP (domotique, scripts, etc.)
- **Suivi conso** : consommation en temps reel, par session et cumul total, sauvegarde sur SPIFFS
- **Multi-WiFi** : jusqu'a 3 reseaux WiFi configures avec priorite et failover automatique
- **Reconnexion WiFi** : si aucun reseau configure n'est visible (au demarrage ou apres une perte), scan toutes les 30 s et reconnexion automatique des qu'un SSID connu revient ; le point d'acces "bicoqueEVSE" reste ouvert en attendant
- **OTA** : mise a jour automatique du firmware depuis le serveur distant, au demarrage puis toutes les heures (jamais pendant une charge)
- **Pages web sur SPIFFS** : telechargees automatiquement depuis le serveur, voir [Pages web](#pages-web-sur-spiffs)
- **Modbus RTU** : communication serie avec le controleur simpleEVSE (9600 bauds)

## Statuts EVSE

| Code | Statut |
|------|--------|
| 0 | N/A |
| 1 | Waiting Car |
| 2 | Car Connected |
| 3 | Charging |
| 4 | Charging |
| 5 | Error |

---

## API Reference

L'ESP expose un serveur HTTP sur le **port 80**. Toutes les reponses JSON utilisent `Content-Type: application/json`.

### Pages web

| Endpoint | Description |
|----------|-------------|
| `GET /` | Dashboard principal (fichier `/web/index.html` du SPIFFS) |
| `GET /config` | Page de configuration (fichier `/web/config.html` du SPIFFS) |
| `GET /debug` | Page debug avec tous les registres Modbus et des formulaires d'ecriture |
| `GET /wifi` | Liste des reseaux visibles et formulaire de configuration WiFi |
| `GET /setting?ssid=<ssid>&pass=<mot de passe>` | Enregistre un reseau WiFi, qui devient le reseau prefere |

### API JSON

#### `GET /jsonInfo`

Retourne les informations completes de la borne.

```json
{
  "version": "1.5.18",
  "powerHardwareLimit": 32,
  "powerOn": 16,
  "currentLimit": 10,
  "consumptionLastCharge": 4500,
  "consumptionLastTime": 3600,
  "consumptionCounter": 12,
  "consumptions": 150000,
  "consumptionActual": 2300,
  "wifiSignal": -45,
  "wifiPower": 20,
  "uptime": 86400,
  "time": 1712534400,
  "statusName": "Charging",
  "enable": 1,
  "status": 3
}
```

#### `GET /api/status`

Retourne l'etat actuel de la borne.

```json
{
  "value": "on",
  "statusCar": "Charging"
}
```

#### `POST /api/status`

Active ou desactive la borne.

**Body :**
```json
{ "action": "on" }
```

**Reponse :**
```json
{
  "msg": "Write on/off done : on",
  "action": "on"
}
```

| Valeur | Effet |
|--------|-------|
| `on` | Active la charge |
| `off` | Desactive la charge |

#### `GET /api/power`

Retourne la limite d'amperage actuelle.

```json
{
  "status": 16
}
```

#### `POST /api/power`

Modifie la limite d'amperage. Peut etre change **pendant la charge**.

Valeurs acceptees : `0` (pas de courant) ou de `5` a la limite materielle de l'EVSE (`powerHardwareLimit`). Toute autre valeur, ou un body sans `action`, renvoie une erreur HTTP 400 et rien n'est ecrit sur l'EVSE.

**Body :**
```json
{ "action": 16 }
```

**Reponse :**
```json
{
  "action": 16
}
```

#### `GET /api/config`

Retourne la configuration complete en JSON (WiFi, EVSE, etc.).

### Commandes via `/write`

Endpoint multi-usage par query parameters :

| Parametre | Valeur | Description |
|-----------|--------|-------------|
| `chargeon` | `yes` | Demarrer la charge |
| `chargeoff` | `yes` | Arreter la charge |
| `amperage` | `0` ou `5` a limite materielle | Regler l'amperage (valeur invalide ignoree) |
| `modbus` | `0` / `1` | Activer/desactiver le Modbus |
| `status` | `0-5` | Forcer un statut EVSE |
| `register` | `<reg>&value=<val>` | Ecriture directe dans un registre Modbus |
| `autostart` | `0` / `1` | Auto-demarrage a la mise sous tension |
| `wifienable` | `0` / `1` | Activer/desactiver le WiFi |
| `relay` | `on` / `off` / `toggle` | Controle du relais |
| `clearall` | `yes` | RAZ des statistiques |
| `setConsumption` | `<value>` | Definir le compteur de consommation total, en Wh |

Exemples :
```
GET /write?chargeon=yes
GET /write?amperage=16
GET /write?relay=toggle
```

### Systeme de fichiers (SPIFFS)

| Endpoint | Description |
|----------|-------------|
| `GET /fs/dir?directory=<path>` | Lister le contenu d'un repertoire |
| `GET /fs/read?file=<path>` | Lire le contenu d'un fichier |
| `GET /fs/del?file=<path>` | Supprimer un fichier |
| `GET /fs/download?file=<path>` | Telecharger un fichier depuis le serveur distant (repond `done` ou `error`) |
| `GET /fs/webupdate` | Forcer le telechargement de toutes les pages web |
| `GET /fs/config` | Fichier `config.json` brut |

### Pages web sur SPIFFS

Les pages `/` et `/config` ne sont plus dans le firmware : ce sont les fichiers du dossier `web/` de ce depot (`index.html`, `config.html`, `style.css`), stockes dans `/web/` sur le SPIFFS de la borne.

- La borne les telecharge depuis `http://esp.bicoque.com/bicoqueEVSE/web/` s'ils manquent, et les retelecharge apres chaque changement de version du firmware (controle au demarrage, au retour du WiFi et toutes les heures).
- Un fichier n'est remplace que si le telechargement est complet (HTTP 200 et taille conforme).
- Tant que les fichiers ne sont pas la (premiere mise en service sans Internet), `/` et `/config` affichent une page de secours avec un lien vers `/wifi` et vers `/fs/webupdate`.
- Pour publier une nouvelle page : la deposer sur le serveur, puis appeler `/fs/webupdate` sur la borne (ou attendre la prochaine version du firmware).

### Autres

| Endpoint | Description |
|----------|-------------|
| `GET /reload` | Recharger les donnees Modbus |
| `GET /reboot` | Redemarrer l'ESP8266 |
| `GET /lcdtest` | Diagnostic de l'ecran LCD : test des resistances de tirage sur D1/D2, scan I2C (fils normaux, inverses, puis broches voisines D3/D4), clignotement du retroeclairage et texte de test. Rapport en texte ; `?hold=<s>` regle la duree d'affichage de chaque test (8 s par defaut) |

---

## Configuration

La configuration est stockee dans `/config.json` sur le SPIFFS :

- **WiFi** : jusqu'a 3 reseaux (SSID, mot de passe, actif/inactif, priorite)
- **EVSE** : autostart
- **Systeme** : nom du logiciel, version

Au premier demarrage, l'ESP cree un point d'acces WiFi **"bicoqueEVSE"** pour la configuration initiale.

## Fonctionnement

### WiFi

- Au demarrage, la borne scanne les reseaux et se connecte au reseau configure visible (le prefere en premier).
- Si aucun reseau configure n'est visible, elle ouvre le point d'acces **"bicoqueEVSE"** (sans mot de passe) et relance un scan toutes les 30 s ; des qu'un SSID connu revient, elle s'y connecte et referme le point d'acces.
- Apres une perte de WiFi : 30 s sont laissees a la reconnexion automatique, puis meme mecanisme.
- Un SSID masque n'est pas trouve par le scan.
- Si le WiFi est desactive dans la config, il reste actif 10 minutes apres le demarrage puis est coupe.

### Consommation

- La consommation est **estimee** : limite de courant x 230 V x duree. Ce n'est pas une mesure du courant reel ; une voiture qui tire moins que la limite est surcomptee.
- Le total et la derniere charge sont sauvegardes dans `/consumption.json` toutes les 10 minutes pendant la charge et a la fin de la charge.
- Les fichiers sont ecrits dans un fichier temporaire puis remplaces, pour ne rien perdre en cas de coupure de courant.

### Mise a jour du firmware (OTA)

- La borne interroge `http://esp.bicoque.com/bicoqueEVSE/update.php` avec sa version, au demarrage puis toutes les heures. Si le serveur lui propose un binaire, elle le flashe et redemarre.
- Aucun controle pendant une charge : il est repousse a l'heure suivante.
- `GET /reboot` force donc un controle immediat.
- Le serveur heberge aussi `log.php` (journal des evenements envoyes par les bornes) et le dossier `web/`.

### Publier une version

1. Modifier `SOFT_VERSION` et `SOFT_DATE` dans `bicoqueEVSE.ino`.
2. Compiler (voir ci-dessous) et copier le resultat sous le nom `bicoqueEVSE.ino.nodemcu.bin` a la racine du depot.
3. Si des pages ont change, deposer d'abord les fichiers de `web/` sur le serveur, dans `bicoqueEVSE/web/`.
4. Pousser sur `master` et mettre le binaire a disposition du serveur de mise a jour. A partir de la, les bornes se mettent a jour seules au prochain controle.
5. Au premier demarrage sur la nouvelle version, chaque borne retelecharge les pages web.

### Securite

Le firmware n'a **aucune authentification** : toute machine du reseau peut piloter la charge, ecrire un registre Modbus, lire la configuration (mots de passe WiFi en clair) ou redemarrer la borne. Le point d'acces de secours est ouvert, et la mise a jour se fait en HTTP sans verification. A n'utiliser que sur un reseau de confiance.

## Compilation

Compile avec `arduino-cli` (ou l'IDE Arduino), carte `esp8266:esp8266:nodemcuv2`.

| Parametre | Valeur |
|-----------|--------|
| Carte | NodeMCU 1.0 (ESP-12E) |
| Core Arduino ESP8266 | 2.7.4 (le code utilise des API supprimees en 3.0 : ne compile pas avec un core 3.x) |
| SDK Espressif | NONOS 2.2.2-dev(38a443e) |
| Taille flash | 4 Mo |
| Mode flash | DIO |
| Frequence flash | 40 MHz |
| Systeme de fichiers | SPIFFS |
| Vitesse serie (debug) | 115200 bauds |

Bibliotheques requises :

- Core ESP8266 : `ESP8266WiFi`, `ESP8266WebServer`, `ESP8266httpUpdate`, `EEPROM`, `FS` (SPIFFS), `Wire`, `SoftwareSerial`
- `ArduinoJson` 6.x (6.21.5 ; ne pas prendre la 7.x)
- `NTPClient` (3.2.1)
- `LiquidCrystal I2C` (1.1.2)
- `ModbusMaster232` et `SoftwareSerial` : dossiers `ModBusMaster232` et `SoftwareSerial` du depot [Trialcommand/ESP8266-Modbus-RTU-Master](https://github.com/Trialcommand/ESP8266-Modbus-RTU-Master), a copier tels quels dans le dossier `libraries` (absents du catalogue Arduino). Il faut **ce** `SoftwareSerial` et non celui du core : la bibliotheque Modbus utilise son constructeur a 4 arguments. Modbus RTU sur RX = GPIO13 (D7), TX = GPIO15 (D8), 9600 bauds.

```bash
arduino-cli core install esp8266:esp8266@2.7.4 \
  --additional-urls https://arduino.esp8266.com/stable/package_esp8266com_index.json
arduino-cli lib install "ArduinoJson@6.21.5" "NTPClient" "LiquidCrystal I2C"
arduino-cli compile -b esp8266:esp8266:nodemcuv2 .
```

## Organisation du depot

| Chemin | Contenu |
|--------|---------|
| `bicoqueEVSE.ino` | Firmware (menus LCD, Modbus, WiFi, serveur web, API) |
| `lib/storage.h` | Lecture / ecriture des fichiers sur SPIFFS |
| `lib/wifi.h` | Pile WiFi (liste de reseaux, point d'acces, scan et reconnexion), commune aux autres firmwares bicoque : le fichier doit rester identique dans chaque projet |
| `web/` | Pages servies par la borne : `index.html`, `config.html`, `style.css` |
| `docs/wiring.png` | Schema de cablage |
| `bicoqueEVSE.ino.nodemcu.bin` | Dernier binaire compile |

Les autres fichiers de `web/` (Bootstrap, jQuery, FontAwesome) datent d'un premier essai et ne sont plus references par les pages.

## Depannage de l'ecran LCD

Ecran retroeclaire mais vide : ouvrir `http://<borne>/lcdtest` (hors charge, le test dure environ 30 s). Le rapport indique :

- si chaque fil de donnees arrive bien sur un module alimente (une ligne qui reste a 0 = fil coupe ou mal branche) ;
- quelles adresses I2C repondent, et sur quelles broches (adresse differente de `0x27`, fils SDA/SCL croises, mauvaises broches) ;
- si le module repond, un clignotement du retroeclairage et un texte de test a observer : liaison bonne mais rien de lisible = contraste a regler (potentiometre au dos du module).

## Limites connues

- Pas d'authentification (voir Securite).
- Consommation estimee et non mesuree.
- Les lectures Modbus en echec ne sont pas distinguees d'une valeur 0.
- Tant que le menu LCD est ouvert, le serveur web ne repond pas.
- Le journal distant (`log.php`) est envoye de facon bloquante : un serveur lent fige la borne quelques secondes.
- Chaque changement d'intensite ecrit aussi la valeur "au demarrage" de l'EVSE (registre 2000), ce qui use son EEPROM en cas de reglages tres frequents.
- La page web propose 6 a 32 A, le menu LCD 5 a 30 A.
- Le firmware ne compile pas avec le core ESP8266 3.x.

## Exemples d'integration

### curl

```bash
# Statut de la borne
curl http://192.168.1.x/api/status

# Activer la charge
curl -X POST http://192.168.1.x/api/status -d '{"action":"on"}'

# Regler a 16A
curl -X POST http://192.168.1.x/api/power -d '{"action":16}'

# Infos completes
curl http://192.168.1.x/jsonInfo
```

### Home Assistant (rest_command)

```yaml
rest_command:
  evse_on:
    url: "http://192.168.1.x/api/status"
    method: POST
    content_type: "application/json"
    payload: '{"action": "on"}'

  evse_set_power:
    url: "http://192.168.1.x/api/power"
    method: POST
    content_type: "application/json"
    payload: '{"action": {{ amperage }}}'
```

## Licence

GNU General Public License v3.0 - voir [LICENSE](LICENSE).
