"""Reads the traced data of a figure that is kept as csv next to the scripts."""
import csv, os

def rows(name):
    """the rows as tuples; numbers as floats, names as they are"""
    def value(s):
        try: return float(s)
        except ValueError: return s
    with open(os.path.join(os.path.dirname(os.path.abspath(__file__)), name)) as file:
        return [tuple(map(value, row)) for row in csv.reader(file)]
