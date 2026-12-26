"""Builds the firmware once and hands out boards that have finished their start."""

from __future__ import annotations

import subprocess
from pathlib import Path

import pytest
from evbsim import Board

ROOT = Path(__file__).resolve().parents[1]
READY = {
    "timer": "kierunek: do przodu\n",
    "recorder": "aby uruchomic rejestrator\n",
    "counter": "oczekuje na instrukcje.\n",
}
FOLDERS = {"timer": "project_1_timer", "recorder": "project_2_recorder", "counter": "project_3_counter"}


@pytest.fixture(scope="session")
def firmware() -> Path:
    subprocess.run(["make", "-s", "-C", str(ROOT / "firmware")], check=True, stdout=subprocess.DEVNULL)
    return ROOT / "firmware" / "build"


@pytest.fixture
def start(firmware):
    """start("timer") gives the new program, start("timer", "class") the hex file that was built in class."""
    boards = []

    def make(app: str, which: str = "new", trace: bool = False, eeprom: bytes = b"") -> Board:
        path = (
            firmware / f"{app}.hex" if which == "new" else ROOT / "coursework" / FOLDERS[app] / "final_avr_studio.hex"
        )
        board = Board(path, trace)
        if eeprom:
            board.set_eeprom(0, eeprom)
        board.wait_for(READY[app], 12_000)
        board.run(60)
        boards.append(board)
        return board

    yield make
    for board in boards:
        board.close()
