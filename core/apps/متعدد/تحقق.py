# Python: التحقق من الطلب وتنظيفه
import decimal

class Cart:
    def __init__(self):
        self.items = []
    def add(self, name, qty, price):
        if qty <= 0:
            raise ValueError('الكمية يجب أن تكون موجبة')
        self.items.append((name, qty, decimal.Decimal(price)))
        return len(self.items)
    def total(self):
        return sum((q * p for _, q, p in self.items), decimal.Decimal(0))
    def names(self):
        return [n for n, _, _ in self.items]

def cart():
    return Cart()
def echo(v):
    return v
def big():
    return 2 ** 70
