#!/usr/bin/env python3
"""Composicion frontend + backend Allegrex (equivalente a upstream r16)."""
import sys, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from frontend import Recomp
from backend_allegrex import AllegrexBackend


class RecompAllegrex(AllegrexBackend, Recomp):
    """Frontend de analisis con la emision Allegrex de referencia."""
    pass
