# Nano 33 IoT V28

Seule la Nano 33 IoT est mise à jour. Liaison UART et carte ESP32 inchangées. Le voyant HA passe au vert après confirmation radio, en attente pendant une lecture récente et au rouge après 90 secondes sans retour. Il ne garantit pas que le poêle fonctionne.

## Première installation USB

Depuis la racine du dépôt, préparer nano33_gateway/secrets.h à partir du modèle. Utiliser un jeton de liaison aléatoire identique à celui du serveur. Créer une seule fois la clé privée par installation et conserver une copie sécurisée hors dépôt.

```sh
python3 - <<'PY'
import os, pathlib
os.umask(0o077)
key = os.urandom(32)
with open('update.key','xb') as f:
    f.write(key)
with open('nano33_gateway/update_key.h','x') as f:
    f.write('static const uint8_t updateKey[32]={'+','.join(map(str,key))+'};')
PY
arduino-cli core install arduino:samd@1.8.14
arduino-cli lib install WiFiNINA ArduinoOTA@1.1.1 Crypto@0.4.0
arduino-cli compile -b arduino:samd:nano_33_iot --build-path "$PWD/build" nano33_gateway
arduino-cli board list
```

Identifier la Nano 33 IoT avant de charger build/nano33_gateway.ino.bin par USB avec Arduino CLI. Conserver le binaire précédent en privé pour un retour USB.

## Mises à jour suivantes

Incrémenter versionAnia dans recovery.h et les textes de version dans le sketch. Conserver les marqueurs OTA26 et READY26. Recompiler comme ci-dessus. Installer cryptography dans un environnement Python local puis lancer `python3 scripts/update_gateway.py` pour contrôler le paquet hors ligne.

Sur le réseau local de confiance uniquement, hors commande ou horaire programmé, arrêter temporairement la passerelle serveur pour libérer la connexion. Lancer `python3 scripts/update_gateway.py --host ADRESSE_DE_LA_NANO` puis relancer le service même en cas d’erreur. Maintenir l’alimentation pendant toute la copie. Confirmer la reprise dans HA et la version par le diagnostic USB ? à 115200 bauds. Ne pas répéter une commande au poêle pour tester.

Le paquet ChaCha20-Poly1305 utilise une clé distincte. La session TCP initiale reste en clair. Ne jamais exposer le port sur Internet. Une panne pendant la réécriture peut nécessiter l’USB.

## Reprise

Après 120 s sans requête valide, la carte relance son Wi-Fi si aucune commande ne bloque la reprise. La Nano réessaie toutes les deux minutes et peut redémarrer après dix minutes sans requête, même si le serveur ne l’a jamais jointe depuis le démarrage. HEALTH26 remet le compteur à zéro. Le watchdog matériel vise environ 32 s de blocage. HEALTH26 fournit durée de fonctionnement, signal et cause du redémarrage. Le passage V26 USB vers V27 Wi-Fi a été vérifié sur un montage. La reprise sur panne prolongée reste à confirmer.
