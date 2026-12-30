# مضيف AUI 1.0 لـ Ruby: الدوال المعرّفة في ملفك، وتُعاد الكائنات مراجعَ
require 'json'
require 'bigdecimal'

out = $stdout.dup
$stdout.reopen($stderr)  # puts في شيفرتك لا يفسد البروتوكول
before = Object.private_instance_methods(false)
load File.expand_path(ARGV[0])
EXPORTS = (Object.private_instance_methods(false) - before).map(&:to_s).sort.freeze
REFS = {}
SAFE = 2**53

def aui_decode(v)
  return v.map { |x| aui_decode(x) } if v.is_a?(Array)
  return v unless v.is_a?(Hash)

  case v['$aui']
  when 'int' then Integer(v['v'])
  when 'decimal' then BigDecimal(v['v'])
  when 'ref' then REFS.fetch(v['id']) { raise ArgumentError, 'مرجع مجهول' }
  when 'map' then v['v'].to_h { |k, x| [k, aui_decode(x)] }
  else v.transform_values { |x| aui_decode(x) }
  end
end

def aui_encode(v, depth = 0)
  raise 'بنية أعمق من الحد' if depth > 100

  case v
  when nil, true, false, String, Float then v
  when Symbol then v.to_s
  when Integer then v.abs > SAFE ? { '$aui' => 'int', 'v' => v.to_s } : v
  when BigDecimal then { '$aui' => 'decimal', 'v' => v.to_s('F') }
  when Array then v.map { |x| aui_encode(x, depth + 1) }
  when Hash
    r = v.to_h { |k, x| [k.to_s, aui_encode(x, depth + 1)] }
    r.key?('$aui') ? { '$aui' => 'map', 'v' => r.to_a } : r
  else
    id = REFS.size + 1
    REFS[id] = v
    { '$aui' => 'ref', 'id' => id, 'type' => v.class.name }
  end
end

def aui_dispatch(method, params)
  case method
  when 'aui.hello' then { 'protocol' => '1.0', 'language' => 'ruby', 'version' => RUBY_VERSION }
  when 'rpc.list' then EXPORTS
  when 'aui.release' then REFS.delete(params[0]) && nil
  when 'aui.call', 'aui.get'
    object = REFS.fetch(params[0]) { raise ArgumentError, 'مرجع مجهول' }
    name = params[1].to_s
    # دوال الكائن نفسه فقط: لا send ولا eval الموروثة
    raise NoMethodError, "لا دالة #{name}" unless (object.public_methods - Object.new.public_methods).include?(name.to_sym)

    aui_encode(object.public_send(name, *aui_decode(params[2..])))
  else
    raise NoMethodError, "دالة غير موجودة: #{method}" unless EXPORTS.include?(method)

    aui_encode(send(method, *aui_decode(params)))
  end
end

$stdin.each_line do |line|
  begin
    request = JSON.parse(line)
    next unless request.is_a?(Hash) && request.key?('id')
  rescue JSON::ParserError
    next
  end
  begin
    reply = JSON.generate({ 'jsonrpc' => '2.0', 'id' => request['id'], 'result' => aui_dispatch(request['method'], request['params'] || []) })
  rescue StandardError, ScriptError => e
    reply = JSON.generate({ 'jsonrpc' => '2.0', 'id' => request['id'], 'error' => { 'code' => -32000, 'message' => "#{e.class}: #{e.message}", 'data' => { 'type' => e.class.name } } })
  end
  out.puts(reply)
  out.flush
end
