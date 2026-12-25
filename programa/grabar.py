"""Graba un programa en el Puya C616EE15 (24 KB) con la Pico como sonda.

  python grabar.py metronomo.bin
"""
import struct, sys, time

BASE, TAM, PAG = 0x08000000, 24 * 1024, 128
FL = 0x40022000
KEYR, SR, CR, OPTR = FL + 0x08, FL + 0x10, FL + 0x14, FL + 0x20
PG, PER, PGSTRT, LOCK = 1 << 0, 1 << 1, 1 << 19, 1 << 31
BSY, ERRORES = 1 << 16, (1 << 4) | (1 << 15)
DHCSR, DEMCR, AIRCR = 0xE000EDF0, 0xE000EDFC, 0xE000ED0C


def leer(t, dir_, n):
    out = []
    for i in range(0, n, 256):
        out += t.read_memory_block32(dir_ + i, min(256, n - i) // 4)
    return struct.pack("<%dI" % len(out), *out)


def esperar(t):
    fin = time.time() + 2
    while True:
        sr = t.read32(SR)
        if not sr & BSY:
            break
        if time.time() > fin:
            raise RuntimeError("la memoria no termina de escribir")
    if sr & ERRORES:
        raise RuntimeError("error de escritura, SR=0x%08x" % sr)


def reiniciar_parado(t):
    """Reinicia y deja el chip parado antes de la primera instruccion."""
    t.write32(DHCSR, 0xA05F0003)
    t.write32(DEMCR, 1)
    t.write32(AIRCR, 0x05FA0004)
    time.sleep(0.1)
    for _ in range(20):
        try:
            if t.read32(DHCSR) & (1 << 17):
                return
        except Exception:
            pass
        time.sleep(0.02)
    raise RuntimeError("el chip no se queda parado tras reiniciar")


def grabar(t, datos, avisa=print):
    idc = t.read32(0x40015800)
    if idc != 0x60001000:
        raise RuntimeError("chip inesperado (0x%08x): no se toca nada" % idc)
    reiniciar_parado(t)
    if t.read32(OPTR) & 0xFF != 0xAA:
        raise RuntimeError("el chip esta protegido: no se toca nada")
    actual = leer(t, BASE, TAM)
    paginas = [i for i in range(0, TAM, PAG) if actual[i:i + PAG] != datos[i:i + PAG]]
    avisa("Paginas por cambiar: %d de %d" % (len(paginas), TAM // PAG))
    if t.read32(CR) & LOCK:
        t.write32(KEYR, 0x45670123)
        t.write32(KEYR, 0xCDEF89AB)
    if t.read32(CR) & LOCK:
        raise RuntimeError("no se ha podido abrir la memoria: no se ha borrado nada")
    try:
        for n, i in enumerate(paginas):
            t.write32(CR, PER)
            t.write32(BASE + i, 0)
            esperar(t)
            pag = struct.unpack("<32I", datos[i:i + PAG])
            if any(w != 0xFFFFFFFF for w in pag):
                t.write32(CR, PG)
                t.write_memory_block32(BASE + i, list(pag[:31]))
                t.write32(CR, PG | PGSTRT)
                t.write32(BASE + i + 124, pag[31])
                esperar(t)
            if n % 16 == 15 or n == len(paginas) - 1:
                avisa("  %d/%d" % (n + 1, len(paginas)))
    finally:
        t.write32(CR, LOCK)
    if leer(t, BASE, TAM) != datos:
        raise RuntimeError("la comprobacion NO coincide: vuelve a ejecutarlo")
    avisa("Comprobado: todo coincide.")


def arrancar(t):
    t.write32(DEMCR, 0)
    try:
        t.write32(DHCSR, 0xA05F0001)      # soltar el nucleo
        t.write32(AIRCR, 0x05FA0004)      # y reiniciar
    except Exception:
        pass


def main():
    if len(sys.argv) != 2:
        print(__doc__)
        return 1
    datos = open(sys.argv[1], "rb").read()
    if not 192 <= len(datos) <= TAM:
        print("Ese archivo no cabe o esta vacio (%d bytes)" % len(datos))
        return 1
    pila, inicio = struct.unpack("<2I", datos[:8])
    if not (0x20000000 < pila <= 0x20000800 and BASE < inicio < BASE + TAM and inicio & 1):
        print("Ese archivo no parece un programa para grabar en este chip.")
        return 1
    datos = datos.ljust(TAM, b"\xff")

    import logging
    from pyocd.core.helpers import ConnectHelper
    logging.getLogger("pyocd").setLevel(logging.CRITICAL)
    print("Conectando... si tarda, quita y pon el cable de 3,3 V (Ctrl+C para salir)")
    while True:
        s = None
        try:
            s = ConnectHelper.session_with_chosen_probe(
                blocking=True, return_first=True, target_override="cortex_m",
                frequency=100000, connect_mode="attach", resume_on_disconnect=False)
            s.open()
            s.target.write32(DHCSR, 0xA05F0003)
            break
        except KeyboardInterrupt:
            raise
        except Exception:
            try:
                if s:
                    s.close()
            except Exception:
                pass
            time.sleep(0.2)
    print("Conectado. No muevas los cables.")
    try:
        grabar(s.target, datos)
        arrancar(s.target)
        print("LISTO: programa grabado y en marcha.")
        return 0
    except Exception as e:
        print("ERROR:", e)
        print("Deja los cables como estan y vuelve a ejecutar el mismo comando.")
        return 2
    finally:
        try:
            s.close()
        except Exception:
            pass


if __name__ == "__main__":
    sys.exit(main())
