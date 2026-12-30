"""Roda uma fatia dos testes de um arquivo: parte.py FATIA DE_QUANTAS ARQUIVO [argumentos dele].

O ctest roda as fatias ao mesmo tempo, e um arquivo demorado termina antes.
"""
import runpy
import sys
import unittest
from pathlib import Path

fatia, quantas = int(sys.argv[1]), int(sys.argv[2])
arquivo = Path(sys.argv[3]).resolve()
sys.argv = sys.argv[3:]
sys.path.insert(0, str(arquivo.parent))
achados = runpy.run_path(str(arquivo), run_name="fatia")


def planos(suite):
    for item in suite:
        if isinstance(item, unittest.TestSuite):
            yield from planos(item)
        else:
            yield item


casos = {c for c in achados.values() if isinstance(c, type) and issubclass(c, unittest.TestCase) and c.__module__ == "fatia"}
testes = sorted((t for c in casos for t in planos(unittest.defaultTestLoader.loadTestsFromTestCase(c))), key=str)
resultado = unittest.TextTestRunner().run(unittest.TestSuite(testes[fatia::quantas]))
sys.exit(not (resultado.wasSuccessful() and resultado.testsRun))
