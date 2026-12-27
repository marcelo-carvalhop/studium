#!/usr/bin/env python3
"""Refaz as sementes de tar de tests/fuzz/sementes/tar: fluxos pequenos, determinísticos, sem nada da máquina.

Cada semente começa por um byte, que o alvo fuzz_tar usa para decidir onde corta o fluxo; depois vem o tar,
terminado pelos dois blocos vazios. Há o que o leitor aceita (cópia, backup, nome longo em pax) e o que ele
recusa (um vínculo, um caminho que sai da cópia, um tamanho que não fecha).

    python3 -I tools/sementes.py
"""
import io
import os
import sys
import tarfile

HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(HERE, 'tests', 'fuzz', 'sementes', 'tar')


def entry(tar, name, data=None, kind=tarfile.REGTYPE, link=''):
    info = tarfile.TarInfo(name)
    info.mtime = 1700000000
    info.mode = 0o600 if kind != tarfile.DIRTYPE else 0o700
    info.uname = info.gname = ''
    info.type = kind
    info.linkname = link
    if data is not None:
        info.size = len(data)
        tar.addfile(info, io.BytesIO(data))
    else:
        tar.addfile(info)


def stream(entries, fmt=tarfile.USTAR_FORMAT):
    buffer = io.BytesIO()
    with tarfile.open(fileobj=buffer, mode='w', format=fmt) as tar:
        for e in entries:
            entry(tar, *e)
    raw = buffer.getvalue()
    # tarfile pads to 10 KiB; the reader needs only the two empty blocks after the last entry.
    end = len(raw.rstrip(b'\0'))
    end += (-end) % 512
    return raw[:end] + b'\0' * 1024


SEEDS = {
    'copia.tar': (7, [('studium/manifesto.json', b'{"formato": "studium-copia", "versao_formato": 1}\n'),
                      ('projeto', None, tarfile.DIRTYPE),
                      ('projeto/projeto.org', b'#+TITLE: Ensaio\n\nTexto com acento: a\xc3\xa7\xc3\xa3o.\n')]),
    'backup.tar': (1, [('backup.json', b'{"formato": "studium-backup", "versao_formato": 1}\n'),
                       ('espaco', None, tarfile.DIRTYPE), ('espaco/Proiecta', None, tarfile.DIRTYPE),
                       ('espaco/Proiecta/tcc/project.json', b'{"id": "tcc"}\n')]),
    'nome-longo.tar': (40, [('projeto/Notae/' + 'a' * 120 + '/fundamenta\u00e7\u00e3o te\u00f3rica.org', b'#+TITLE: Nota\n')],
                       tarfile.PAX_FORMAT),
    'vinculo.tar': (3, [('projeto/atalho.org', None, tarfile.SYMTYPE, 'projeto/projeto.org')]),
    'fora.tar': (5, [('../fora.txt', b'fora\n')]),
}


def main():
    os.makedirs(OUT, exist_ok=True)
    for name, spec in SEEDS.items():
        cut, entries = spec[0], spec[1]
        fmt = spec[2] if len(spec) > 2 else tarfile.USTAR_FORMAT
        data = bytes([cut]) + stream(entries, fmt)
        with open(os.path.join(OUT, name), 'wb') as f:
            f.write(data)
    # A size that does not close: the header promises more than the stream has.
    whole = stream([('projeto/curto.txt', b'x' * 600)])
    with open(os.path.join(OUT, 'truncado.tar'), 'wb') as f:
        f.write(bytes([2]) + whole[:512 + 100])
    print('\n'.join(sorted(os.listdir(OUT))))


if __name__ == '__main__':
    sys.exit(main())
