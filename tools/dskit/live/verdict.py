"""The one JSON verdict of a live run. Exit 0 only on pass."""
import json

FIELDS = ('scenario', 'tag', 'pass', 'checks', 'crash', 'hang', 'stall', 'saves_unchanged', 'slots_verify', 'durations', 'artifacts')


class Verdict:
    def __init__(self, scenario, tag, required=()):
        self.scenario, self.tag, self.required = scenario, tag, tuple(required)
        self.checks, self.details, self.findings = {}, {}, {}
        self.saves_unchanged, self.slots_verify = None, {}
        self.durations, self.artifacts, self.notes, self.error = {}, [], {}, None

    def check(self, name, value, **detail):
        self.checks[name] = bool(value)
        if detail: self.details[name] = detail
        return bool(value)

    def finding(self, finding):
        """finding: {kind: crash|hang|stall|exit, slot, detail}. The first one of a kind is kept."""
        if finding['kind'] == 'exit':
            self.checks['process_alive'] = False
        self.findings.setdefault(finding['kind'], finding)

    @property
    def ok(self):
        if self.error or not self.checks: return False
        if any(k in self.findings for k in ('crash', 'hang', 'stall', 'exit')): return False
        if not all(self.checks.values()): return False
        if any(r not in self.checks for r in self.required): return False
        # saves_unchanged is information only (the real saves are not protected): see warnings
        if not self.slots_verify or not all(v is True for v in self.slots_verify.values()): return False
        return True

    def result(self):
        out = {'scenario': self.scenario, 'tag': self.tag, 'pass': self.ok, 'checks': dict(self.checks),
               'crash': self.findings.get('crash', False), 'hang': self.findings.get('hang', False),
               'stall': self.findings.get('stall', False), 'saves_unchanged': self.saves_unchanged,
               'slots_verify': dict(self.slots_verify), 'durations': dict(self.durations), 'artifacts': list(self.artifacts)}
        if 'exit' in self.findings: out['exit'] = self.findings['exit']
        missing = [r for r in self.required if r not in self.checks]
        if missing: out['missing_checks'] = missing
        if self.details: out['details'] = self.details
        if self.notes: out['notes'] = self.notes
        if self.error: out['error'] = self.error
        if self.saves_unchanged is not True:
            out['warnings'] = ['the real saves changed or could not be compared (not a failure)']
        return out

    def dumps(self):
        return json.dumps(self.result(), indent=2, sort_keys=True)
