# Ruby: سجل التدقيق
class Audit
  def initialize = @events = []
  def record(event)
    @events << event
    @events.size
  end
  def all = @events
end

def audit = Audit.new
def echo(v) = v
def fail_now = raise(ArgumentError, 'سبب واضح')
