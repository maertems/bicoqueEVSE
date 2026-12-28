# bicoqueEVSE

Controle local et distant d'une borne de recharge [simpleEVSE](http://evracing.cz/simple-evse-wallbox) via un ESP8266, avec ecran LCD, bouton physique et interface WiFi.

## Materiel necessaire

| Composant | Detail |
|-----------|--------|
| ESP8266 | NodeMCU recommande |
| Ecran LCD | 20x4 avec interface I2C (adresse 0x27) |
| Bouton poussoir | Controle local |
| Relais | Optionnel - reset hardware de l'EVSE |
| simpleEVSE | [evracing.cz](http://evracing.cz/simple-evse-wallbox) |

## Branchements

| Fonction | GPIO | Pin NodeMCU |
|----------|------|-------------|
| Bouton | GPIO12 | D6 |
| Relais | GPIO14 | D5 |
| I2C SDA (LCD) | GPIO4 | D2 |
| I2C SCL (LCD) | GPIO5 | D1 |
| Modbus TX (SoftwareSerial) | GPIO15 | D8 |
| Modbus RX (SoftwareSerial) | GPIO13 | D7 |

## Fonctionnalites

- **Controle local** : demarrer/arreter la charge, regler l'amperage, activer l'autostart via le bouton et l'ecran LCD
- **Interface web** : dashboard complet accessible sur le reseau local (port 80)
- **API REST** : piloter la borne depuis n'importe quel client HTTP (domotique, scripts, etc.)
- **Suivi conso** : consommation en temps reel, par session et cumul total, sauvegarde sur SPIFFS
- **Multi-WiFi** : jusqu'a 3 reseaux WiFi configures avec priorite et failover automatique
- **Reconnexion WiFi** : si aucun reseau configure n'est visible (au demarrage ou apres une perte), scan toutes les 30 s et reconnexion automatique des qu'un SSID connu revient ; le point d'acces "bicoqueEVSE" reste ouvert en attendant
- **OTA** : mise a jour firmware via le serveur distant (appui long > 5s sur le bouton)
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
| `GET /` | Dashboard principal |
| `GET /config` | Page de configuration |
| `GET /debug` | Page debug avec tous les registres Modbus |
| `GET /wifi` | Configuration WiFi |
| `GET /setting` | Page de reglages |

### API JSON

#### `GET /jsonInfo`

Retourne les informations completes de la borne.

```json
{
  "version": "1.5.15",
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

### Pages web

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

---

## Configuration

La configuration est stockee dans `/config.json` sur le SPIFFS :

- **WiFi** : jusqu'a 3 reseaux (SSID, mot de passe, actif/inactif, priorite)
- **EVSE** : autostart
- **Systeme** : nom du logiciel, version

Au premier demarrage, l'ESP cree un point d'acces WiFi **"bicoqueEVSE"** pour la configuration initiale.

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

Apache License 2.0
