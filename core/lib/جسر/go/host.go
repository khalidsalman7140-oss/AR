// مضيف AUI 1.0 لـ Go: عرّف في ملفك  var Exports = map[string]any{"اسم": دالة}
package main

import (
	"bufio"
	"encoding/json"
	"fmt"
	"math/big"
	"os"
	"reflect"
	"sort"
	"strconv"
	"strings"
)

// Decimal مبلغ دقيق يُنقل نصاً
type Decimal string

var refs = map[int64]any{}
var counter int64

const safe = int64(1) << 53

// untag يفك الوسوم في أي عمق ويحول الأعداد إلى int64 أو float64
func untag(v any) (any, error) {
	switch x := v.(type) {
	case json.Number:
		if i, err := x.Int64(); err == nil {
			return i, nil
		}
		return x.Float64()
	case []any:
		out := make([]any, len(x))
		for i, item := range x {
			u, err := untag(item)
			if err != nil {
				return nil, err
			}
			out[i] = u
		}
		return out, nil
	case map[string]any:
		out := map[string]any{}
		switch x["$aui"] {
		case "ref":
			id, _ := x["id"].(json.Number).Int64()
			o, found := refs[id]
			if !found {
				return nil, fmt.Errorf("مرجع مجهول")
			}
			return o, nil
		case "int":
			b, ok := new(big.Int).SetString(fmt.Sprint(x["v"]), 10)
			if !ok {
				return nil, fmt.Errorf("عدد غير صالح")
			}
			if b.IsInt64() {
				return b.Int64(), nil
			}
			return b, nil
		case "decimal":
			return Decimal(fmt.Sprint(x["v"])), nil
		case "map":
			pairs, _ := x["v"].([]any)
			for _, p := range pairs {
				kv, ok := p.([]any)
				if !ok || len(kv) != 2 {
					return nil, fmt.Errorf("خريطة غير صالحة")
				}
				u, err := untag(kv[1])
				if err != nil {
					return nil, err
				}
				out[fmt.Sprint(kv[0])] = u
			}
			return out, nil
		}
		for k, item := range x {
			u, err := untag(item)
			if err != nil {
				return nil, err
			}
			out[k] = u
		}
		return out, nil
	}
	return v, nil
}

func decode(v any, t reflect.Type) (reflect.Value, error) {
	u, err := untag(v)
	if err != nil {
		return reflect.Value{}, err
	}
	if u == nil {
		return reflect.Zero(t), nil
	}
	if r := reflect.ValueOf(u); r.Type().AssignableTo(t) {
		return r, nil
	}
	raw, err := json.Marshal(u)
	if err != nil {
		return reflect.Value{}, err
	}
	p := reflect.New(t)
	err = json.Unmarshal(raw, p.Interface())
	return p.Elem(), err
}

func encode(v reflect.Value, depth int) (any, error) {
	if depth > 100 {
		return nil, fmt.Errorf("بنية أعمق من الحد")
	}
	if !v.IsValid() {
		return nil, nil
	}
	if d, ok := v.Interface().(Decimal); ok {
		return map[string]any{"$aui": "decimal", "v": string(d)}, nil
	}
	if b, ok := v.Interface().(*big.Int); ok {
		return map[string]any{"$aui": "int", "v": b.String()}, nil
	}
	switch v.Kind() {
	case reflect.Interface:
		return encode(v.Elem(), depth+1)
	case reflect.Int, reflect.Int8, reflect.Int16, reflect.Int32, reflect.Int64:
		if i := v.Int(); i > safe || i < -safe {
			return map[string]any{"$aui": "int", "v": strconv.FormatInt(i, 10)}, nil
		}
		return v.Int(), nil
	case reflect.Uint, reflect.Uint8, reflect.Uint16, reflect.Uint32, reflect.Uint64:
		return v.Uint(), nil
	case reflect.Bool, reflect.String, reflect.Float32, reflect.Float64:
		return v.Interface(), nil
	case reflect.Slice, reflect.Array:
		out := []any{}
		for i := 0; i < v.Len(); i++ {
			x, err := encode(v.Index(i), depth+1)
			if err != nil {
				return nil, err
			}
			out = append(out, x)
		}
		return out, nil
	case reflect.Map:
		out := map[string]any{}
		for _, k := range v.MapKeys() {
			x, err := encode(v.MapIndex(k), depth+1)
			if err != nil {
				return nil, err
			}
			out[fmt.Sprint(k.Interface())] = x
		}
		if _, reserved := out["$aui"]; reserved {
			pairs := []any{}
			for k, x := range out {
				pairs = append(pairs, []any{k, x})
			}
			return map[string]any{"$aui": "map", "v": pairs}, nil
		}
		return out, nil
	case reflect.Pointer:
		if v.IsNil() {
			return nil, nil
		}
		counter++
		refs[counter] = v.Interface()
		return map[string]any{"$aui": "ref", "id": counter, "type": v.Elem().Type().Name()}, nil
	}
	raw, err := json.Marshal(v.Interface())
	if err != nil {
		return nil, err
	}
	var out any
	err = json.Unmarshal(raw, &out)
	return out, err
}

func invoke(f reflect.Value, args []any) (result any, err error) {
	defer func() {
		if p := recover(); p != nil {
			err = fmt.Errorf("panic: %v", p)
		}
	}()
	t := f.Type()
	if t.Kind() != reflect.Func || t.IsVariadic() || t.NumIn() != len(args) {
		return nil, fmt.Errorf("عدد وسائط غير صحيح")
	}
	in := make([]reflect.Value, len(args))
	for i, a := range args {
		if in[i], err = decode(a, t.In(i)); err != nil {
			return nil, fmt.Errorf("وسيط %d: %v", i+1, err)
		}
	}
	out := f.Call(in)
	if n := len(out); n > 0 && t.Out(n-1) == reflect.TypeOf((*error)(nil)).Elem() {
		if e, _ := out[n-1].Interface().(error); e != nil {
			return nil, e
		}
		out = out[:n-1]
	}
	if len(out) == 0 {
		return nil, nil
	}
	return encode(out[0], 0)
}

func ref(v any) (reflect.Value, error) {
	n, ok := v.(json.Number)
	if ok {
		id, _ := n.Int64()
		if o, found := refs[id]; found {
			return reflect.ValueOf(o), nil
		}
	}
	return reflect.Value{}, fmt.Errorf("مرجع مجهول")
}

func dispatch(method string, p []any) (any, error) {
	switch method {
	case "aui.hello":
		return map[string]any{"protocol": "1.0", "language": "go"}, nil
	case "rpc.list":
		names := []string{}
		for n := range Exports {
			names = append(names, n)
		}
		sort.Strings(names)
		return names, nil
	case "aui.release":
		if n, ok := p[0].(json.Number); ok {
			id, _ := n.Int64()
			delete(refs, id)
		}
		return nil, nil
	case "aui.call", "aui.get":
		if len(p) < 2 {
			return nil, fmt.Errorf("وسائط ناقصة")
		}
		o, err := ref(p[0])
		if err != nil {
			return nil, err
		}
		name, _ := p[1].(string)
		if method == "aui.call" {
			m := o.MethodByName(name)
			if !m.IsValid() {
				return nil, fmt.Errorf("لا دالة %s", name)
			}
			return invoke(m, p[2:])
		}
		f := reflect.Indirect(o).FieldByName(name)
		if !f.IsValid() || !f.CanInterface() {
			return nil, fmt.Errorf("لا حقل %s", name)
		}
		return encode(f, 0)
	}
	f, ok := Exports[method]
	if !ok {
		return nil, fmt.Errorf("دالة غير موجودة: %s", method)
	}
	return invoke(reflect.ValueOf(f), p)
}

func main() {
	out := bufio.NewWriter(os.Stdout)
	os.Stdout = os.Stderr
	in := bufio.NewScanner(os.Stdin)
	in.Buffer(make([]byte, 1<<20), 16<<20)
	encoder := json.NewEncoder(out)
	encoder.SetEscapeHTML(false)
	for in.Scan() {
		d := json.NewDecoder(strings.NewReader(in.Text()))
		d.UseNumber()
		var request struct {
			ID     any    `json:"id"`
			Method string `json:"method"`
			Params []any  `json:"params"`
		}
		if d.Decode(&request) != nil || request.ID == nil {
			continue
		}
		reply := map[string]any{"jsonrpc": "2.0", "id": request.ID}
		result, err := dispatch(request.Method, request.Params)
		if err != nil {
			reply["error"] = map[string]any{"code": -32000, "message": err.Error()}
		} else {
			reply["result"] = result
		}
		if encoder.Encode(reply) != nil {
			encoder.Encode(map[string]any{"jsonrpc": "2.0", "id": request.ID, "error": map[string]any{"code": -32000, "message": "نتيجة غير قابلة للنقل"}})
		}
		out.Flush()
	}
}
