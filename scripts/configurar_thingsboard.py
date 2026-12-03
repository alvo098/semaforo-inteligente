#!/usr/bin/env python3
"""Configura o ThingsBoard do semáforo inteligente de uma vez, a partir dos arquivos da pasta thingsboard/.

Faz, nesta ordem (cada passo pula o que já existe, então pode rodar de novo sem problema):
  1. perfil de device "semaforo" com os dois alarmes   (thingsboard/device_profile_semaforo.json)
  2. device "Semaforo-Grupo01" usando esse perfil
  3. repasse da telemetria ao Node-RED na Root Rule Chain (script TBEL + REST API Call)
  4. dashboard "Semaforo Inteligente" apontando para o device (thingsboard/dashboard_semaforo.json)
  5. grava o token do device no secrets.h do firmware (o token nunca é impresso na tela)

Uso (com o docker compose já no ar):
  python scripts/configurar_thingsboard.py --ip <IP do notebook no hotspot>

Opções:
  --ip X.X.X.X   grava também o TB_HOST no secrets.h (veja o IP com "ipconfig" conectado ao hotspot)
  --recriar      apaga e recria o dashboard
  --url URL      endereço do ThingsBoard (padrão http://localhost:8080)
  --secrets ARQ  outro arquivo secrets.h a atualizar (padrão: o do firmware)

Só usa a biblioteca padrão do Python 3.
"""
import argparse, json, os, re, shutil, sys, time, uuid, urllib.error, urllib.request

RAIZ = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
PASTA_TB = os.path.join(RAIZ, "thingsboard")
PASTA_FW = os.path.join(RAIZ, "firmware", "semaforo_inteligente")
NOME_DEVICE = "Semaforo-Grupo01"
NOME_PERFIL = "semaforo"
NOME_DASH = "Semaforo Inteligente"
URL_NODERED = "http://nodered:1880/tb/telemetria"   # "nodered" é o nome do serviço no docker-compose.yml

try:
    sys.stdout.reconfigure(encoding="utf-8")
except AttributeError:
    pass

ap = argparse.ArgumentParser(description="Configura o ThingsBoard do semáforo.")
ap.add_argument("--url", default="http://localhost:8080")
ap.add_argument("--usuario", default="tenant@thingsboard.org")
ap.add_argument("--senha", default="tenant")
ap.add_argument("--ip", help="IP do notebook no hotspot, gravado como TB_HOST no secrets.h")
ap.add_argument("--recriar", action="store_true", help="apaga e recria o dashboard")
ap.add_argument("--secrets", default=os.path.join(PASTA_FW, "secrets.h"),
                help="arquivo secrets.h a atualizar (padrão: o do firmware)")
ARGS = ap.parse_args()
JWT = None


def req(metodo, caminho, corpo=None, cru=False):
    dados = json.dumps(corpo).encode() if corpo is not None else None
    r = urllib.request.Request(ARGS.url + caminho, data=dados, method=metodo)
    r.add_header("Content-Type", "application/json")
    if JWT:
        r.add_header("X-Authorization", "Bearer " + JWT)
    try:
        with urllib.request.urlopen(r, timeout=30) as resp:
            txt = resp.read().decode()
            return json.loads(txt) if txt else None
    except urllib.error.HTTPError as e:
        if cru:
            raise
        if e.code == 404:
            return None
        raise SystemExit(f"ERRO {e.code} em {metodo} {caminho}: {e.read().decode()[:300]}")


def ler_json(nome):
    with open(os.path.join(PASTA_TB, nome), encoding="utf-8") as f:
        return json.load(f)


def entrar():
    """Espera o ThingsBoard subir (a primeira vez leva alguns minutos) e faz login."""
    global JWT
    for tentativa in range(60):
        try:
            JWT = req("POST", "/api/auth/login", {"username": ARGS.usuario, "password": ARGS.senha}, cru=True)["token"]
            print("ThingsBoard pronto em", ARGS.url)
            return
        except urllib.error.HTTPError as e:
            if e.code == 401:
                raise SystemExit("Login recusado: confira --usuario e --senha.")
            # 3xx/5xx: o ThingsBoard ainda está inicializando
            if tentativa == 0:
                print("Esperando o ThingsBoard subir (pode levar uns 5 minutos)...")
            time.sleep(10)
        except (urllib.error.URLError, ConnectionError, TimeoutError, OSError, TypeError):
            if tentativa == 0:
                print("Esperando o ThingsBoard subir (pode levar uns 5 minutos)...")
            time.sleep(10)
    raise SystemExit("ThingsBoard não respondeu. Confira com 'docker compose ps' e 'docker compose logs thingsboard'.")


# ------------------------------------------------------------------ 1. perfil com alarmes
def perfil():
    existentes = req("GET", "/api/deviceProfiles?pageSize=100&page=0")["data"]
    for p in existentes:
        if p["name"] == NOME_PERFIL:
            print(f"1. perfil '{NOME_PERFIL}' já existe")
            return p["id"]
    p = ler_json("device_profile_semaforo.json")
    # Campos que apontam para entidades do ThingsBoard de origem não valem aqui.
    for campo in ("id", "tenantId", "createdTime", "defaultRuleChainId", "defaultDashboardId",
                  "firmwareId", "softwareId", "defaultEdgeRuleChainId", "provisionDeviceKey"):
        p[campo] = None
    p["name"], p["default"] = NOME_PERFIL, False
    novo = req("POST", "/api/deviceProfile", p)
    alarmes = [a["alarmType"] for a in novo["profileData"].get("alarms") or []]
    print(f"1. perfil '{NOME_PERFIL}' criado com os alarmes: {alarmes}")
    return novo["id"]


# ------------------------------------------------------------------ 2. device
def device(id_perfil):
    d = req("GET", f"/api/tenant/devices?deviceName={NOME_DEVICE}")
    if d:
        if d["deviceProfileId"]["id"] != id_perfil["id"]:
            d["deviceProfileId"] = id_perfil
            d = req("POST", "/api/device", d)
            print(f"2. device '{NOME_DEVICE}' já existia; perfil trocado para '{NOME_PERFIL}'")
        else:
            print(f"2. device '{NOME_DEVICE}' já existe")
    else:
        d = req("POST", "/api/device", {"name": NOME_DEVICE, "label": "Semáforo em frente ao hospital",
                                        "deviceProfileId": id_perfil})
        print(f"2. device '{NOME_DEVICE}' criado")
    return d


# ------------------------------------------------------------------ 3. repasse ao Node-RED
SCRIPT = ("msg.ts = metadata.ts;\nmsg.device = metadata.deviceName;\n"
          "return {msg: msg, metadata: metadata, msgType: msgType};")


def rule_chain():
    raiz = [r for r in req("GET", "/api/ruleChains?pageSize=100&page=0")["data"] if r.get("root")][0]
    md = req("GET", f"/api/ruleChain/{raiz['id']['id']}/metadata")
    nomes = [n["name"] for n in md["nodes"]]
    if "Node-RED" in nomes:
        print("3. repasse ao Node-RED já existe na Root Rule Chain")
        return
    sw = nomes.index("Message Type Switch")
    pos = md["nodes"][sw]["additionalInfo"] or {"layoutX": 300, "layoutY": 150}
    rest = req("GET", "/api/component/org.thingsboard.rule.engine.rest.TbRestApiCallNode")
    cfg = rest["configurationDescriptor"]["nodeDefinition"]["defaultConfiguration"]
    cfg.update({"restEndpointUrlPattern": URL_NODERED, "requestMethod": "POST",
                "headers": {"Content-Type": "application/json"}})
    md["nodes"].append({"type": "org.thingsboard.rule.engine.transform.TbTransformMsgNode",
                        "name": "adicionar ts e device", "debugSettings": None, "singletonMode": False,
                        "configurationVersion": 0,
                        "configuration": {"scriptLang": "TBEL", "tbelScript": SCRIPT, "jsScript": SCRIPT},
                        "additionalInfo": {"description": "", "layoutX": pos["layoutX"] + 330,
                                           "layoutY": pos["layoutY"] + 250}})
    md["nodes"].append({"type": "org.thingsboard.rule.engine.rest.TbRestApiCallNode",
                        "name": "Node-RED", "debugSettings": None, "singletonMode": False,
                        "configurationVersion": rest.get("configurationVersion", 0), "configuration": cfg,
                        "additionalInfo": {"description": "", "layoutX": pos["layoutX"] + 630,
                                           "layoutY": pos["layoutY"] + 250}})
    i_script, i_rest = len(md["nodes"]) - 2, len(md["nodes"]) - 1
    md["connections"] += [{"fromIndex": sw, "toIndex": i_script, "type": "Post telemetry"},
                          {"fromIndex": i_script, "toIndex": i_rest, "type": "Success"}]
    req("POST", "/api/ruleChain/metadata", md)
    print("3. repasse ao Node-RED adicionado: Message Type Switch -> adicionar ts e device -> Node-RED")


# ------------------------------------------------------------------ 4. dashboard
def dashboard(dev):
    for d in req("GET", "/api/tenant/dashboards?pageSize=100&page=0")["data"]:
        if d["title"] == NOME_DASH:
            if not ARGS.recriar:
                print(f"4. dashboard '{NOME_DASH}' já existe (use --recriar para refazer)")
                return d["id"]["id"]
            req("DELETE", f"/api/dashboard/{d['id']['id']}")
    exp = ler_json("dashboard_semaforo.json")
    cfg = exp["configuration"]
    # O alias exportado aponta para o device do ThingsBoard de origem: troca pelo device daqui.
    for alias in cfg.get("entityAliases", {}).values():
        f = alias.get("filter", {})
        if f.get("type") == "singleEntity":
            f["singleEntity"] = {"entityType": "DEVICE", "id": dev["id"]["id"]}
    novo = req("POST", "/api/dashboard", {"title": NOME_DASH, "configuration": cfg})
    print(f"4. dashboard '{NOME_DASH}' criado com {len(cfg.get('widgets', {}))} widgets")
    return novo["id"]["id"]


# ------------------------------------------------------------------ 5. secrets.h
def gravar_secrets(dev):
    cred = req("GET", f"/api/device/{dev['id']['id']}/credentials")
    token = cred["credentialsId"]
    destino = ARGS.secrets
    if not os.path.exists(destino):
        shutil.copy(os.path.join(PASTA_FW, "secrets_example.h"), destino)
        print("5. secrets.h criado a partir do secrets_example.h")
    with open(destino, encoding="utf-8") as f:
        s = f.read()
    s = re.sub(r'(#define\s+TB_TOKEN\s+)"[^"]*"', lambda m: m.group(1) + f'"{token}"', s)
    if ARGS.ip:
        s = re.sub(r'(#define\s+TB_HOST\s+)"[^"]*"', lambda m: m.group(1) + f'"{ARGS.ip}"', s)
    with open(destino, "w", encoding="utf-8") as f:
        f.write(s)
    print(f"5. token do device gravado em {os.path.relpath(destino, RAIZ)} (não é exibido)")
    if ARGS.ip:
        print(f"   TB_HOST = {ARGS.ip}")
    else:
        print("   TB_HOST não mudou: rode de novo com --ip <IP do notebook no hotspot>")
    if '"NOME_DA_REDE"' in s or '"SENHA_DA_REDE"' in s:
        print("   Falta preencher WIFI_SSID e WIFI_SENHA no secrets.h (faça você mesmo, não cole a senha em chats).")


if __name__ == "__main__":
    entrar()
    id_perfil = perfil()
    dev = device(id_perfil)
    rule_chain()
    id_dash = dashboard(dev)
    gravar_secrets(dev)
    print(f"\nPronto. Dashboard: {ARGS.url}/dashboards/{id_dash}")
    print("Próximo passo: gravar o firmware no ESP32 (Partition Scheme: Huge APP) e abrir o Monitor Serial a 115200;")
    print("deve aparecer '[MQTT] conectando ao ThingsBoard... ok'.")
