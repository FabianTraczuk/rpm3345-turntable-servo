"""
monitor.py - Lee el puerto del adaptador USB-RS232 y muestra lo que manda el micro.

Uso:
	python monitor.py		lista los puertos disponibles
	python monitor.py COM5		abre COM5 a 38400 8N1 y muestra lo que llega

Frame: START (FE FE) | CMD (1) | LONGITUD (1) | DATOS (n, texto) | CHKSUM (1) | END (FF FF)
CHKSUM = XOR de CMD + LONGITUD + DATOS.

Muestra cada byte en hexa y, cuando arma un frame completo, el comando y sus datos.
Responde NAK si el CHKSUM da mal, y OK a todo lo demas. OK, ERR y NAK cierran la conversacion: no se responden.
Al arrancar muestra la tabla de teclas: las que mandan un frame (KEYS) y los interruptores
que cambian la respuesta (TOGGLES: NAK a todo, o no responder), y la de comandos que se
escriben con Ctrl+E (COMMANDS).
Si no puede abrir el puerto dice por que (no existe u ocupado), lista los puertos y sale.
El latido (TLM cada 500 ms) arranca oculto: se sigue contestando, pero no se muestra. Ctrl+L lo muestra.
El OK que se le contesta a cada TLM nunca se muestra.
Ctrl+R graba / corta la captura en captura.csv (al lado de monitor.py; cada captura nueva lo pisa):
cada TLM con flush por linea, M = marca, y una linea por vuelta en pantalla (en rojo si algun
iman pasa el 0,3 %).

Requiere pyserial:  pip install pyserial
"""

import ctypes
import msvcrt
import os
import sys
import time

try:
	import serial
	import serial.tools.list_ports
except ImportError:
	print("Falta la libreria pyserial. Instalarla con:  pip install pyserial")
	sys.exit(1)

BAUD_RATE = 38400
START = b"\xfe\xfe"
END = b"\xff\xff"
MAX_DATA = 121

# Codigos de comando (CMD)
CMD_NAMES = {
	0x01: "OK",
	0x02: "ERR",
	0x03: "NAK",
	0x04: "TLM",
	0x05: "ADC",
	0x06: "FLT",
	0x07: "PAR",
	0x08: "GETONE",
	0x09: "GETALL",
	0x0A: "SET",
	0x0B: "RUN",
	0x0C: "SPEED",
	0x0D: "STOP",
	0x0E: "RESET",
	0x0F: "DEFAULTS",
	0x10: "CAL",
}

# Estado de la huella de los imanes (campo 9 del TLM)
FP_NAMES = {"0": "SIN", "1": "CALIBRANDO", "2": "IDENTIFICANDO", "3": "OK"}
CMD_CODES = {name: code for code, name in CMD_NAMES.items()}

# Teclas: (codigo de la tecla, nombre, CMD que manda, modo, descripcion)
# Modo: "normal"; "bad_chk" = CHKSUM mal a proposito; "cut" = frame cortado, pausa y el frame entero
# La misma lista arma la tabla de ayuda y despacha las teclas
KEYS = [
	(b"\x0f", "Ctrl+O", CMD_CODES["OK"], "normal", "OK a mano: el micro no contesta"),
	(b"\x10", "Ctrl+P", CMD_CODES["STOP"], "normal", "STOP: para el motor (OK). Ya parado o en falla: ERR,STATE"),
	(b"\x15", "Ctrl+U", 0x20, "normal", "CMD que no existe: el micro contesta ERR,CMD"),
	(b"\x02", "Ctrl+B", CMD_CODES["STOP"], "bad_chk", "STOP con CHKSUM mal: el micro contesta NAK"),
	(b"\x14", "Ctrl+T", CMD_CODES["STOP"], "cut", "Frame cortado + STOP: el timeout descarta el cortado y el STOP para el motor (OK; ya parado: ERR,STATE)"),
]
# Interruptores: (codigo de la tecla, nombre, modo de respuesta, descripcion). Uno solo a la vez
TOGGLES = [
	(b"\x0e", "Ctrl+N", "nak", "Responder NAK a todo: el micro reintenta 3 veces"),
	(b"\x18", "Ctrl+X", "silent", "No responder nada: el micro sigue sin trabarse"),
]
ANSWER_TEXT = {"normal": "normal (OK)", "nak": "NAK a todo", "silent": "no responde"}
# Tecla para escribir un comando a mano: NOMBRE y despues los DATOS. Ej: SET RPM33,33.4
TYPE_KEY = (b"\x05", "Ctrl+E", "Escribir un comando: SET RPM33,33.4 / GETONE RPM33 / GETALL")
answer_mode = "normal"
# Tecla para mostrar u ocultar el latido: los TLM y el OK que se les contesta. Arranca oculto
TLM_KEY = (b"\x0c", "Ctrl+L", "Mostrar / ocultar los TLM (el latido) y su OK")
show_tlm = False
# Tecla para mostrar u ocultar los bytes en hexa de cada frame. Arranca oculto: se ve la traduccion
HEX_KEY = (b"\x0b", "Ctrl+K", "Mostrar / ocultar los bytes en hexa de cada frame")
show_hex = False
# Captura: Ctrl+R graba / corta; mientras graba, M pone una marca. Arranca apagada
CAPTURE_KEY = (b"\x12", "Ctrl+R", "Grabar / cortar la captura en captura.csv (mientras graba: M = marca)")
CAPTURE_FILE = os.path.join(os.path.dirname(os.path.abspath(__file__)), "captura.csv")
CAPTURE_FIELDS = "pc_s,ms,state,speed,magnet,rev_us,seg_us,duty,meas_us,fp,alert,event"
CAPTURE_LIMIT = 0.3	# % iman a iman para resaltar la vuelta
capture = None	# captura en curso: archivo, inicio, marcas y la vuelta en curso
STATE_NAMES = {"0": "STARTUP", "1": "RUN", "2": "STOP", "3": "FAULT"}
FAULT_NAMES = {"1": "fusible", "2": "sobrecorriente", "3": "plato quieto", "4": "sobrevelocidad: MOSFET en corto?",
	"5": "por debajo del rango"}
# Comandos que se mandan con Ctrl+E: (nombre, forma de escribirlo, descripcion)
COMMANDS = [
	("GETONE", "GETONE nombre", "Lee un parametro: contesta PAR nombre,valor"),
	("GETALL", "GETALL", "Lee todos los parametros, uno por PAR"),
	("SET", "SET nombre,valor", "Cambia un parametro y lo graba en EEPROM"),
	("RUN", "RUN", "Arranca el motor (solo en STOP)"),
	("STOP", "STOP", "Para el motor (en STARTUP y RUN)"),
	("SPEED", "SPEED 33 / SPEED 45", "OK si coincide con el interruptor 33/45; si no, ERR,STATE"),
	("CAL", "CAL", "Calibra de nuevo la huella de los imanes (~1 min, no tocar el plato)"),
	("DEFAULTS", "DEFAULTS", "Vuelve los parametros a los de fabrica y los graba"),
	("RESET", "RESET", "Sin efecto por ahora"),
]
PARAMS = "START_SPD (sin uso), RPM33, RPM45, MAGNETS, DUTY33, DUTY45, KP, KI"
USAGE = "python monitor.py COM5"
CUT_BYTES = 4	# cuantos bytes del frame manda cortado
CUT_PAUSE = 0.1	# segundos entre el frame cortado y el entero: mas que el timeout de 20 ms

# Colores ANSI
RESET = "\033[0m"
DIM = "\033[2m"
BOLD = "\033[1m"
RED = "\033[91m"
GREEN = "\033[92m"
YELLOW = "\033[93m"
BLUE = "\033[94m"
MAGENTA = "\033[95m"
CYAN = "\033[96m"
WHITE = "\033[97m"

COLOR_START = CYAN
COLOR_END = MAGENTA

# Color de cada comando
CMD_COLORS = {
	"OK": GREEN,
	"ERR": RED,
	"NAK": RED,
	"FLT": RED + BOLD,
	"TLM": BLUE,
	"ADC": BLUE,
	"PAR": CYAN,
	"GETONE": YELLOW,
	"GETALL": YELLOW,
	"SET": YELLOW,
	"RUN": YELLOW,
	"SPEED": YELLOW,
	"STOP": YELLOW,
	"RESET": YELLOW,
	"DEFAULTS": YELLOW,
	"CAL": YELLOW,
}

#------------------------------------------------------------
def enable_colors():
	# Habilita los colores ANSI en la consola de Windows (ENABLE_VIRTUAL_TERMINAL_PROCESSING)
	kernel32 = ctypes.windll.kernel32
	handle = kernel32.GetStdHandle(-11)	# STD_OUTPUT_HANDLE
	mode = ctypes.c_uint32()
	if kernel32.GetConsoleMode(handle, ctypes.byref(mode)):
		kernel32.SetConsoleMode(handle, mode.value | 0x0004)

#------------------------------------------------------------
def now():
	return DIM + time.strftime("%H:%M:%S") + RESET

#------------------------------------------------------------
def registry_ports():
	# Los puertos serie que Windows tiene registrados (HARDWARE\DEVICEMAP\SERIALCOMM). Hace falta
	# porque en algunas PC la lista de pyserial viene vacia aunque el puerto exista
	ports = []
	try:
		import winreg
		key = winreg.OpenKey(winreg.HKEY_LOCAL_MACHINE, r"HARDWARE\DEVICEMAP\SERIALCOMM")
		i = 0
		while True:
			try:
				ports.append(str(winreg.EnumValue(key, i)[1]))
			except OSError:
				break
			i += 1
		winreg.CloseKey(key)
	except OSError:
		pass
	return sorted(ports)

#------------------------------------------------------------
def list_ports():
	# Puertos disponibles: los de pyserial, con su descripcion; si no ve ninguno, los del registro
	try:
		ports = [(p.device, p.description) for p in serial.tools.list_ports.comports()]
	except Exception:
		ports = []
	if not ports:
		ports = [(name, "") for name in registry_ports()]
	if not ports:
		print(RED + "No hay puertos serie: conectar el adaptador USB-RS232." + RESET)
		return
	print(BOLD + "Puertos disponibles:" + RESET)
	for device, description in ports:
		print("\t" + YELLOW + device + RESET + "\t" + description)

#------------------------------------------------------------
def print_usage():
	# Ejemplo de uso con el primer puerto disponible; si no hay ninguno, COM5
	try:
		ports = [p.device for p in serial.tools.list_ports.comports()]
	except Exception:
		ports = []
	ports = ports or registry_ports()
	example = USAGE.replace("COM5", ports[0]) if ports else USAGE
	print(BOLD + "Uso:" + RESET + "  " + YELLOW + example + RESET + DIM + "   (el puerto del adaptador USB-RS232)" + RESET)

#------------------------------------------------------------
def open_port(name):
	# Abre el puerto. Si no puede, explica por que, muestra los puertos y el uso, y sale sin traceback
	try:
		return serial.Serial(name, BAUD_RATE, bytesize=8, parity="N", stopbits=1, timeout=0.1)
	except (serial.SerialException, ValueError, OSError) as ex:
		print(RED + BOLD + "No se pudo abrir " + name + "." + RESET)
		text = str(ex)
		if ("PermissionError" in text) or ("denegado" in text) or ("denied" in text):
			print(RED + "Esta ocupado: lo tiene abierto otro programa (otro monitor, un script de ensayo o una terminal)." + RESET)
		elif ("FileNotFoundError" in text) or ("no puede encontrar" in text) or ("cannot find" in text):
			print(RED + "Ese puerto no existe: revisar el nombre o que el adaptador este conectado." + RESET)
		else:
			print(RED + "Motivo: " + text + RESET)
		print()
		list_ports()
		print()
		print_usage()
		sys.exit(1)

#------------------------------------------------------------
def reopen_port(port, name):
	# Cierra y vuelve a abrir el puerto despues de errores de linea. Si el adaptador se desconecto,
	# reintenta cada 2 s hasta que vuelva o se apriete Ctrl+C
	print(now() + "  " + YELLOW + "Reabriendo " + name + "..." + RESET)
	try:
		port.close()
	except Exception:
		pass
	while True:
		try:
			time.sleep(1)
			port.open()
			print(now() + "  " + GREEN + name + " abierto de nuevo." + RESET)
			return
		except (serial.SerialException, OSError) as ex:
			print(now() + "  " + RED + "No se puede abrir " + name + " (" + str(ex) + "). Reintento en 2 s; Ctrl+C para salir." + RESET)
			time.sleep(1)

#------------------------------------------------------------
def color_bytes(chunk):
	# Hexa de cada byte, sin espacios (la fila no se desarma); 0xFE (START) y 0xFF (END) en color
	out = []
	for b in chunk:
		if b == 0xFE:
			out.append(COLOR_START + BOLD + "FE" + RESET)
		elif b == 0xFF:
			out.append(COLOR_END + BOLD + "FF" + RESET)
		else:
			out.append(WHITE + "%02X" % b + RESET)
	return "".join(out)

#------------------------------------------------------------
def hex_part(chunk):
	# Los bytes del frame, solo si se pidieron con HEX_KEY
	return ("     " + color_bytes(chunk)) if show_hex else ""

#------------------------------------------------------------
def checksum(cmd, data):
	# XOR de CMD + LONGITUD + DATOS
	x = cmd ^ len(data)
	for b in data:
		x ^= b
	return x

#------------------------------------------------------------
def build_frame(cmd, text="", bad_chk=False):
	# Arma START + CMD + LONGITUD + DATOS + CHKSUM + END. bad_chk: CHKSUM mal a proposito
	data = text.encode("ascii")
	chk = checksum(cmd, data)
	if bad_chk:
		chk ^= 0x55
	return START + bytes([cmd, len(data)]) + data + bytes([chk]) + END

#------------------------------------------------------------
def parse_frames(buffer):
	# Saca del buffer los frames completos y lo que se descarta.
	# Devuelve una lista de (cmd, texto, chk_ok, bytes_crudos); cmd = None para basura descartada.
	frames = []
	while True:
		s = buffer.find(START)
		if s < 0:
			keep = 1 if buffer[-1:] == b"\xfe" else 0	# guarda un posible FE suelto al final
			if len(buffer) > keep:
				frames.append((None, "", False, bytes(buffer[:len(buffer) - keep])))
				del buffer[:len(buffer) - keep]
			break
		if s > 0:
			frames.append((None, "", False, bytes(buffer[:s])))
			del buffer[:s]
		if len(buffer) < 4:
			break
		cmd = buffer[2]
		length = buffer[3]
		if length > MAX_DATA:
			frames.append((None, "", False, bytes(buffer[:2])))	# LONGITUD imposible: no era un START de verdad
			del buffer[:2]
			continue
		total = 2 + 1 + 1 + length + 1 + 2
		if len(buffer) < total:
			break
		if bytes(buffer[total - 2:total]) != END:
			frames.append((None, "", False, bytes(buffer[:2])))	# el END no esta donde dice la LONGITUD
			del buffer[:2]
			continue
		data = bytes(buffer[4:4 + length])
		ok = buffer[4 + length] == checksum(cmd, data)
		frames.append((cmd, data.decode("ascii", "replace"), ok, bytes(buffer[:total])))
		del buffer[:total]
	return frames

#------------------------------------------------------------
def duty_pct(raw):
	# Duty del TLM (8.8 sobre OCR0A, TOP = 255) en %
	return int(raw) / 256 * 100 / 255

#------------------------------------------------------------
def translate(name, text):
	# El TLM y el FLT en palabras: TIME=12.345 STAT=RUN VEL=33 IMAN=3 RPM=33.412 TRAMO=12.48%.
	# Campos: ms, estado, velocidad, iman, vuelta (us), tramo desde el iman anterior (us),
	# duty (8.8), vuelta que usa el PI (us, iman a iman), estado de la huella. Iman, vuelta, tramo
	# y la del PI vienen vacios en el latido. Lo demas, tal cual
	f = text.split(",")
	if name == "TLM" and len(f) >= 3:
		out = ["TIME=%.3f" % (int(f[0]) / 1000)]
		if f[1] != "":
			out.append("STAT=" + STATE_NAMES.get(f[1], f[1]))
		if f[2] != "":
			out.append("VEL=" + f[2])
		if len(f) >= 6 and f[4] != "" and int(f[4]) > 0:
			out.append("IMAN=" + f[3])
			out.append("RPM=%.3f" % (60e6 / int(f[4])))
			if len(f) >= 8 and f[7] != "" and int(f[7]) > 0:
				out.append("RPM_IMAN=%.3f" % (60e6 / int(f[7])))
			out.append("TRAMO=%.2f%%" % (int(f[5]) * 100 / int(f[4])))
		if len(f) >= 7 and f[6] != "":
			out.append("DUTY=%.2f%%" % duty_pct(f[6]))
		if len(f) >= 9 and f[8] != "":
			out.append("HUELLA=" + FP_NAMES.get(f[8], f[8]))
		if len(f) >= 10 and f[9] == "1":
			out.append("ALERTA=SOBREVELOCIDAD")
		return " ".join(out)
	if name == "FLT" and len(f) >= 2:
		return "FALLA=%s (%s) TIME=%.3f" % (f[0], FAULT_NAMES.get(f[0], "?"), int(f[1]) / 1000)
	return text

#------------------------------------------------------------
def color_frame(cmd, text, ok):
	name = CMD_NAMES.get(cmd, "0x%02X?" % cmd)
	color = CMD_COLORS.get(name, WHITE)
	line = COLOR_START + "[" + RESET + color + BOLD + name + RESET
	if text:
		try:
			shown = translate(name, text) if ok else text
		except (ValueError, IndexError, ZeroDivisionError):
			shown = text	# un campo raro: se muestra crudo
		line += DIM + " | " + RESET + shown
	line += COLOR_END + "]" + RESET
	if not ok:
		line += "  " + RED + BOLD + "checksum MAL" + RESET
	return line

#------------------------------------------------------------
def send(port, name, text="", quiet=False):
	send_code(port, CMD_CODES[name], text, False, quiet)

#------------------------------------------------------------
def send_code(port, cmd, text="", bad_chk=False, quiet=False):
	# Manda por codigo: sirve para un CMD que no existe o un CHKSUM mal (pruebas). quiet: no lo muestra
	frame = build_frame(cmd, text, bad_chk)
	try:
		port.write(frame)
	except (serial.SerialException, OSError) as ex:
		print(now() + "  " + RED + BOLD + "No se pudo mandar " + CMD_NAMES.get(cmd, "0x%02X" % cmd) + ": " + str(ex) + RESET)
		return
	if quiet or (cmd == CMD_CODES["OK"] and not bad_chk):	# el OK no se muestra nunca
		return
	print(now() + "  " + DIM + "TX" + RESET + "   " + color_frame(cmd, text, not bad_chk) + hex_part(frame))

#------------------------------------------------------------
def send_key(port, cmd, mode):
	# Lo que manda una tecla de KEYS segun su modo
	if mode == "cut":
		frame = build_frame(cmd)[:CUT_BYTES]
		try:
			port.write(frame)
		except (serial.SerialException, OSError) as ex:
			print(now() + "  " + RED + BOLD + "No se pudo mandar el frame cortado: " + str(ex) + RESET)
			return
		print(now() + "  " + DIM + "TX" + RESET + "   " + RED + "[cortado]" + RESET + "     " + color_bytes(frame))
		time.sleep(CUT_PAUSE)
	send_code(port, cmd, "", mode == "bad_chk")

#------------------------------------------------------------
def key_frame(cmd, mode):
	# El frame de una tecla, en texto para la tabla de ayuda
	frame = color_bytes(build_frame(cmd, "", mode == "bad_chk"))
	if mode == "cut":
		frame = color_bytes(build_frame(cmd)[:CUT_BYTES]) + DIM + " + %d ms + " % (CUT_PAUSE * 1000) + RESET + frame
	return frame

#------------------------------------------------------------
def answer(port, cmd, ok, quiet=False):
	# NAK si el checksum da mal; OK a todo lo demas.
	# OK, ERR y NAK cierran la conversacion: no se responden.
	# Los interruptores de TOGGLES cambian la respuesta, para probar al micro. quiet: no se muestra
	if answer_mode == "silent":
		return
	if not ok:
		send(port, "NAK")
		return
	if CMD_NAMES.get(cmd) in ("OK", "ERR", "NAK"):
		return
	if answer_mode == "nak":
		send(port, "NAK", "", quiet)
		return
	if CMD_NAMES.get(cmd) == "TLM":
		quiet = True	# el OK al TLM sale igual, pero no se muestra: molesta
	send(port, "OK", "", quiet)

#------------------------------------------------------------
def toggle(mode):
	# Prende o apaga un modo de respuesta de TOGGLES; uno solo a la vez
	global answer_mode
	answer_mode = "normal" if answer_mode == mode else mode
	print(now() + "  " + YELLOW + BOLD + "Respuesta: " + ANSWER_TEXT[answer_mode] + RESET)

#------------------------------------------------------------
def type_command(port):
	# Pide un comando por teclado y lo manda. Mientras se escribe no se muestra lo que llega:
	# queda en el puerto y aparece al volver
	try:
		line = input(YELLOW + BOLD + "Comando> " + RESET).strip()
	except (EOFError, KeyboardInterrupt):
		print(DIM + "  (cancelado)" + RESET)
		return
	if not line:
		return
	parts = line.split(None, 1)
	name = parts[0].upper()
	text = parts[1] if len(parts) > 1 else ""
	if name not in CMD_CODES:
		print(RED + "No existe el comando " + name + ". Comandos: " + ", ".join(c[0] for c in COMMANDS) + RESET)
		return
	try:
		text.encode("ascii")
	except UnicodeEncodeError:
		print(RED + "Solo caracteres ASCII: sin acentos ni simbolos raros." + RESET)
		return
	if len(text) > MAX_DATA:
		print(RED + "Datos demasiado largos: %d caracteres, el maximo es %d." % (len(text), MAX_DATA) + RESET)
		return
	send(port, name, text)

#------------------------------------------------------------
def print_keys():
	# Tabla de teclas al arrancar: CMD | teclas | descripcion | frame que manda
	rows = []
	for code, keys, cmd, mode, desc in KEYS:
		rows.append((CMD_NAMES.get(cmd, "0x%02X" % cmd), keys, desc, key_frame(cmd, mode)))
	for code, keys, mode, desc in TOGGLES:
		rows.append(("-", keys, desc, DIM + "interruptor: no manda nada" + RESET))
	rows.append(("-", TYPE_KEY[1], TYPE_KEY[2], DIM + "el que se escriba" + RESET))
	rows.append(("-", TLM_KEY[1], TLM_KEY[2], DIM + "interruptor: arranca oculto" + RESET))
	rows.append(("-", HEX_KEY[1], HEX_KEY[2], DIM + "interruptor: arranca oculto" + RESET))
	rows.append(("-", CAPTURE_KEY[1], CAPTURE_KEY[2], DIM + "interruptor: arranca apagada" + RESET))
	w_cmd = max(len("CMD"), max(len(r[0]) for r in rows))
	w_key = max(len("Teclas"), max(len(r[1]) for r in rows))
	w_desc = max(len("Descripcion"), max(len(r[2]) for r in rows))
	print()
	print(BOLD + "CMD".ljust(w_cmd) + " | " + "Teclas".ljust(w_key) + " | " + "Descripcion".ljust(w_desc) + " | Frame que manda" + RESET)
	print(DIM + "-" * (w_cmd + w_key + w_desc + 9 + 20) + RESET)
	for name, keys, desc, frame in rows:
		color = CMD_COLORS.get(name, WHITE)
		print(color + BOLD + name.ljust(w_cmd) + RESET + " | " + YELLOW + keys.ljust(w_key) + RESET + " | " + desc.ljust(w_desc) + " | " + frame)
	print()

#------------------------------------------------------------
def print_commands():
	# Tabla de comandos que se escriben con Ctrl+E: CMD | como se escribe | descripcion
	w_cmd = max(len("CMD"), max(len(c[0]) for c in COMMANDS))
	w_syn = max(len("Se escribe"), max(len(c[1]) for c in COMMANDS))
	print(BOLD + "Comandos (Ctrl+E y escribirlo)" + RESET)
	print(BOLD + "CMD".ljust(w_cmd) + " | " + "Se escribe".ljust(w_syn) + " | Descripcion" + RESET)
	print(DIM + "-" * (w_cmd + w_syn + 60) + RESET)
	for name, syntax, desc in COMMANDS:
		print(CMD_COLORS.get(name, WHITE) + BOLD + name.ljust(w_cmd) + RESET + " | " + YELLOW + syntax.ljust(w_syn) + RESET + " | " + desc)
	print(DIM + "Parametros: " + PARAMS + RESET)
	print()

#------------------------------------------------------------
def clock(seconds):
	# mm:ss desde el inicio de la captura
	return "%02d:%02d" % (int(seconds) // 60, int(seconds) % 60)

#------------------------------------------------------------
def capture_start():
	# Abre captura.csv (lo pisa) y empieza a grabar
	global capture
	try:
		f = open(CAPTURE_FILE, "w")
	except OSError as ex:
		print(now() + "  " + RED + BOLD + "No se pudo abrir " + CAPTURE_FILE + ": " + str(ex) + RESET)
		return
	f.write(CAPTURE_FIELDS + "\n")
	f.flush()
	capture = {"file": f, "t0": time.time(), "marks": 0, "rev": []}
	print(now() + "  " + GREEN + BOLD + "Captura grabando en " + CAPTURE_FILE + RESET + "   " + YELLOW + BOLD + "M" + RESET + " = marca   " + YELLOW + BOLD + "Ctrl+R" + RESET + " = cortar")

#------------------------------------------------------------
def capture_stop():
	# Cierra la captura y muestra el resumen
	global capture
	if capture is None:
		return
	elapsed = time.time() - capture["t0"]
	capture["file"].close()
	print(now() + "  " + GREEN + BOLD + "Captura cortada: %s grabado, %d marcas. Archivo: %s" % (clock(elapsed), capture["marks"], CAPTURE_FILE) + RESET)
	capture = None

#------------------------------------------------------------
def capture_event(text):
	# Una fila sin TLM: marca, falla, CHKSUM mal o error de linea
	if capture is None:
		return
	capture["file"].write("%.3f,,,,,,,,,,,%s\n" % (time.time() - capture["t0"], text.replace(",", ";")))
	capture["file"].flush()

#------------------------------------------------------------
def capture_mark():
	capture["marks"] += 1
	capture_event("MARCA %d" % capture["marks"])
	print(YELLOW + BOLD + "  %s  ======== MARCA %d ========" % (clock(time.time() - capture["t0"]), capture["marks"]) + RESET)

#------------------------------------------------------------
def capture_tlm(text):
	# Graba el TLM y, al pasar el iman 0, muestra una linea con la vuelta
	t = time.time() - capture["t0"]
	f = (text.split(",") + [""] * 10)[:10]
	capture["file"].write("%.3f,%s,\n" % (t, ",".join(f)))
	capture["file"].flush()
	try:
		if f[4] == "" or f[7] == "":
			return
		capture["rev"].append(60e6 / int(f[7]))
		if f[3] != "0":
			return
		target = 33.3333 if f[2] == "33" else 45.0
		lo = min(capture["rev"])
		hi = max(capture["rev"])
		capture["rev"] = []
		dev = max(abs(lo / target - 1), abs(hi / target - 1)) * 100
		line = "  %s  RPM %.3f  iman a iman %.3f .. %.3f  duty %5.2f %%  huella %s" % (clock(t), 60e6 / int(f[4]), lo, hi, duty_pct(f[6]), FP_NAMES.get(f[8], f[8]))
		if f[9] == "1":
			line += "  ALERTA"
		print(((RED + BOLD) if dev > CAPTURE_LIMIT else "") + line + RESET)
	except (ValueError, ZeroDivisionError):
		pass	# un campo raro: queda grabado, no se muestra

#------------------------------------------------------------
def main():
	global show_tlm, show_hex
	enable_colors()

	if (len(sys.argv) < 2) or (sys.argv[1] in ("-h", "--help", "/?")):
		list_ports()
		print()
		print_usage()
		return
	name = sys.argv[1].upper()

	port = open_port(name)
	print(BOLD + "Escuchando " + YELLOW + name + RESET + BOLD + " a %d 8N1." % BAUD_RATE + RESET + DIM + "  Ctrl+C para salir." + RESET)
	print_keys()
	print_commands()

	buffer = bytearray()
	errors = 0
	try:
		while True:
			if msvcrt.kbhit():
				key = msvcrt.getch()
				for code, keys, cmd, mode, desc in KEYS:
					if key == code:
						send_key(port, cmd, mode)
				for code, keys, mode, desc in TOGGLES:
					if key == code:
						toggle(mode)
				if key == TYPE_KEY[0]:
					type_command(port)
				if key == TLM_KEY[0]:
					show_tlm = not show_tlm
					print(now() + "  " + YELLOW + BOLD + "Latido (TLM): " + ("se muestra" if show_tlm else "oculto") + RESET)
				if key == HEX_KEY[0]:
					show_hex = not show_hex
					print(now() + "  " + YELLOW + BOLD + "Hexa: " + ("se muestra" if show_hex else "oculto") + RESET)
				if key == CAPTURE_KEY[0]:
					if capture is None:
						capture_start()
					else:
						capture_stop()
				if (key in (b"m", b"M")) and (capture is not None):
					capture_mark()
			try:
				waiting = port.in_waiting	# cuantos bytes hay; asi no se bloquea esperando
				if waiting == 0:
					time.sleep(0.01)
					continue
				chunk = port.read(waiting)
				errors = 0
			except (serial.SerialException, OSError) as ex:
				# El driver del adaptador reporta un problema de la linea, o se desconecto. No cortar.
				errors += 1
				print(now() + "  " + RED + BOLD + "ERROR de linea" + RESET + "  " + RED + str(ex) + RESET)
				capture_event("ERROR de linea")
				time.sleep(0.5)
				if errors >= 3:
					reopen_port(port, name)
					errors = 0
				continue
			if not chunk:
				continue
			buffer += chunk

			for cmd, text, ok, raw in parse_frames(buffer):
				quiet = (CMD_NAMES.get(cmd) == "TLM") and ok and not show_tlm	# el latido, oculto
				if CMD_NAMES.get(cmd) == "OK" and ok:
					quiet = True	# el OK no se muestra nunca
				if cmd is None:	# bytes que no forman un frame
					print(now() + "  " + DIM + "RX" + RESET + "   " + RED + "[basura]" + RESET + "     " + color_bytes(raw))
					continue
				if not quiet:
					print(now() + "  " + DIM + "RX" + RESET + "   " + color_frame(cmd, text, ok) + hex_part(raw))
				answer(port, cmd, ok, quiet)
				if capture is not None:
					if not ok:
						capture_event("CHKSUM mal")
					elif CMD_NAMES.get(cmd) == "TLM":
						capture_tlm(text)
					elif CMD_NAMES.get(cmd) == "FLT":
						capture_event("FLT " + text)
	except KeyboardInterrupt:
		print()
		print(DIM + "Cerrado." + RESET)
	except Exception as ex:
		print()
		print(RED + BOLD + "Error inesperado, el monitor se cierra: " + RESET + RED + type(ex).__name__ + ": " + str(ex) + RESET)
		sys.exit(1)
	finally:
		capture_stop()	# si estaba grabando, cierra el archivo con lo capturado
		try:
			port.close()
		except Exception:
			pass

#------------------------------------------------------------
if __name__ == "__main__":
	main()
