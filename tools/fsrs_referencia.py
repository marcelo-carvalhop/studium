#!/usr/bin/env python3
# Valores de referência do FSRS-6 para o teste mem_001 (tests/fixtures/fsrs/referencia-fsrs6.json).
#
# A referência é a implementação py-fsrs do projeto open-spaced-repetition (licença MIT), na versão fixada
# abaixo: os números saem dela, nunca do Studium. Para gerar de novo, num ambiente Python à parte:
#
#   python3 -m venv /tmp/fsrs && /tmp/fsrs/bin/pip install fsrs==6.3.4
#   /tmp/fsrs/bin/python tools/fsrs_referencia.py > tests/fixtures/fsrs/referencia-fsrs6.json
#
# Os passos de aprendizado e de reaprendizado ficam vazios e o sorteio dos intervalos desligado, para que cada
# revisão use só as fórmulas do modelo. O Studium marca o cartão não lembrado para o mesmo dia, como faz o
# passo de reaprendizado da referência; por isso o teste compara o intervalo só das revisões lembradas.
import json
import sys
from datetime import datetime, timedelta, timezone
from importlib.metadata import version

import fsrs
from fsrs import Card, Rating, Scheduler

VERSION = "6.3.4"
if version("fsrs") != VERSION:
    sys.exit("fsrs_referencia: a referência é a py-fsrs " + VERSION + ", não a " + version("fsrs") + ".")

START = datetime(2027, 1, 1, 12, 0, tzinfo=timezone.utc)

# Cada cenário: (nome, [(dia, nota), ...]); o dia conta a partir do primeiro, e várias revisões no mesmo dia
# usam a estabilidade de curto prazo.
SCENARIOS = [
    ("bom nos intervalos", None),  # preenchido abaixo: cada revisão no dia marcado pela anterior
    ("notas misturadas e atrasos", [(0, 3), (3, 2), (10, 4), (40, 1), (41, 3), (100, 3), (101, 2), (400, 3)]),
    ("lapso depois de muito tempo", [(0, 4), (8, 4), (60, 4), (900, 1), (901, 3), (905, 3)]),
    ("no mesmo dia, até o piso", [(0, 1), (0, 1), (0, 1), (0, 1), (0, 1), (0, 1), (1, 3), (1, 3), (3, 3)]),
    ("anos sem revisar", [(0, 3), (2, 3), (3652, 3), (7304, 1), (7305, 4)]),
    ("sempre fácil, até o limite", None),  # preenchido abaixo
    ("sempre difícil", [(0, 2), (1, 2), (3, 2), (7, 2), (15, 2), (31, 2), (63, 2)]),
    ("esquecido em todas", [(0, 1), (1, 1), (2, 1), (4, 1), (8, 1), (16, 1)]),
]

PARAMETERS = {
    "publicados": tuple(fsrs.scheduler.DEFAULT_PARAMETERS),
    # Os limites inferiores das duas implementações coincidem, menos w19, que no Studium não desce de 0,01.
    "limites inferiores": tuple(
        0.01 if i == 19 else v for i, v in enumerate(fsrs.scheduler.LOWER_BOUNDS_PARAMETERS)
    ),
    "limites superiores": tuple(fsrs.scheduler.UPPER_BOUNDS_PARAMETERS),
    "ajustados": (0.4, 1.8, 3.1, 15.7, 7.1, 0.6, 2.2, 0.01, 1.4, 0.12, 0.95, 1.9, 0.08, 0.31, 1.2, 0.4, 2.6,
                  0.6, 0.2, 0.09, 0.25),
}


def scheduler(w, retention):
    return Scheduler(parameters=w, desired_retention=retention, learning_steps=(), relearning_steps=(),
                     maximum_interval=36500, enable_fuzzing=False)


def run(s, reviews):
    card, out = Card(), []
    for day, grade in reviews:
        when = START + timedelta(days=day)
        before = s.get_card_retrievability(card, when) if card.last_review else None
        card, _ = s.review_card(card, Rating(grade), when)
        out.append({"dia": day, "nota": grade, "r_antes": before, "estabilidade": card.stability,
                    "dificuldade": card.difficulty, "intervalo": (card.due - when).days})
    return out


def following(s, grade, count):
    card, reviews, day = Card(), [], 0
    for _ in range(count):
        reviews.append((day, grade))
        when = START + timedelta(days=day)
        card, _ = s.review_card(card, Rating(grade), when)
        day += (card.due - when).days
    return reviews


cases = []
for pname, w in PARAMETERS.items():
    for retention in ((0.85, 0.9, 0.95) if pname == "publicados" else (0.9,)):
        s = scheduler(w, retention)
        for name, reviews in SCENARIOS:
            if name == "bom nos intervalos":
                reviews = following(s, 3, 12)
            elif name == "sempre fácil, até o limite":
                reviews = following(s, 4, 10)
            cases.append({"cenario": name, "parametros": pname, "w": list(w), "retencao": retention,
                          "revisoes": run(s, reviews)})

json.dump({
    "formato": "studium-fsrs-referencia",
    "versao_formato": 1,
    "referencia": "py-fsrs " + VERSION + " (open-spaced-repetition, licença MIT)",
    "gerado_por": "tools/fsrs_referencia.py",
    "configuracao": "sem passos de aprendizado nem de reaprendizado, sem sorteio, intervalo máximo de 36500 dias",
    "casos": cases,
}, sys.stdout, ensure_ascii=False, indent=1)
sys.stdout.write("\n")
