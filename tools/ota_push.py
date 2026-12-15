#!/usr/bin/env python3
"""Wyślij obraz OTA (tools/mkota.py) do głowicy przez Home Assistant -> MQTT -> Zigbee2MQTT.

  HA_URL=http://homeassistant.local:8123 HA_TOKEN=... tools/ota_push.py build/trvfw.ota.json "Salon TRV"

Publikuje zigbee2mqtt/<urządzenie>/set {"mcu_ota": {...}} usługą mqtt.publish (bez dostępu do brokera).
Postęp: encje mcu_ota_state / mcu_ota_progress urządzenia.
"""
import argparse, json, os, sys, urllib.request


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('image', help='*.ota.json from tools/mkota.py')
    ap.add_argument('device', help='Zigbee2MQTT friendly name')
    ap.add_argument('--base-topic', default='zigbee2mqtt')
    ap.add_argument('--url', default=os.environ.get('HA_URL', 'http://homeassistant.local:8123'))
    ap.add_argument('--token', default=os.environ.get('HA_TOKEN'))
    a = ap.parse_args()
    if not a.token:
        sys.exit('set HA_TOKEN (long-lived access token) or pass --token')

    img = json.load(open(a.image))
    img.pop('base', None)
    body = json.dumps({'topic': f'{a.base_topic}/{a.device}/set', 'payload': json.dumps({'mcu_ota': img})}).encode()
    req = urllib.request.Request(f'{a.url}/api/services/mqtt/publish', data=body, method='POST',
                                 headers={'Authorization': f'Bearer {a.token}', 'Content-Type': 'application/json'})
    with urllib.request.urlopen(req, timeout=30) as r:
        print(f'{a.device}: {img["size"]} B, version {img["version"]} -> HTTP {r.status}')


if __name__ == '__main__':
    main()
