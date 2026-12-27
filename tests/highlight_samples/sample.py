#!/usr/bin/env python3
"""A module string
over two lines with a \t."""
import re

@decorated
class Counter(object):
    def __init__(self, start=0x10, *names):
        self.total = start + 3.5j  # TODO: a note
        self.text = f"{self.total!r:>10} and {names[0]}" + r'\d+' + b"\x00".hex()

    async def run(self):
        for name in range(10):
            if name is not None and not False:
                yield lambda x: x ** 2
        raise ValueError('it\'s wrong')
