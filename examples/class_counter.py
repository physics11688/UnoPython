class Counter:
    def __init__(self,n):
        self.n=n
    def add(self,v):
        self.n+=v
        return self.n
class Twice(Counter):
    def add(self,v):
        return Counter.add(self,2*v)
c=Twice(1)
print(c.add(3))
print([i*i for i in range(6) if i%2==0])
try:
    print(1/0)
except ZeroDivisionError as e:
    print(e)
