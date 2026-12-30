<?php
// PHP: صياغة تقرير كما في أنظمة الويب القديمة
class Report {
    public array $lines = [];
    public function add(string $line): int { $this->lines[] = $line; return count($this->lines); }
    public function text(): string { return implode(' | ', $this->lines); }
}
function report() { return new Report(); }
function echo_value($v) { return $v; }
function divide($a, $b) { return intdiv($a, $b); }
