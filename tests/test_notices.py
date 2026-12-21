import sys
import threading
import time
import unittest
from pathlib import Path
from unittest.mock import Mock

root = Path(__file__).resolve().parents[1]
sys.path[:0] = [str(root / 'radio'), str(root / 'server/app')]
from bridge import Service
from state import Consensus, DisplayNotices, frame_crc


class TestNotices(unittest.TestCase):
    def setUp(self):
        self.service = Service(Mock(), ':memory:')
        self.addCleanup(self.service.db.close)
        self.service.monitor = threading.current_thread()
        self.service.consensus = Consensus()
        self.service.notices = DisplayNotices()
        self.index = 0

    def feed(self, text):
        self.index += 1
        data = bytes([16]) + text.ljust(16).encode('latin1')
        packet = data + frame_crc(data).to_bytes(2, 'little')
        frame = dict(frame_hex=packet.hex(), continuous_verified=True)
        meta = dict(neutral_poll=True, continuous_verified=True, tx_rc=0,
                    rx_rc=0, tx_errors=0, tx_restarts=0)
        self.service.observe_poll((self.index, time.time(), [frame], meta))
        return self.service.state()[1].get('mode')

    def test_interrupted_display(self):
        self.assertIsNone(self.feed('OFF'))
        self.assertEqual(self.feed('OFF'), 'OFF_DISPLAY')
        self.assertIsNone(self.feed('POWER   FLAME'))
        self.assertEqual(self.feed('POWER   FLAME'), 'NOTICE')
        self.assertNotEqual(self.feed('reg 15&C  15:13 '), 'AUTO')
        self.assertEqual(self.feed('reg 15&C  15:13 '), 'AUTO')
        self.assertNotEqual(self.feed('blocage échoué'), 'AUTO')
        self.assertEqual(self.feed('blocage échoué'), 'FAULT')

    def test_reserve_expires(self):
        self.feed('reserve  765')
        self.assertEqual(self.feed('reserve  761'), 'NOTICE')
        self.assertEqual(self.service.state()[1]['reserve_counter'], 761)
        self.assertIsNone(self.service.notices.snapshot(time.time() + 11))
