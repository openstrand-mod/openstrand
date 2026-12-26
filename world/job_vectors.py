"""Test vectors for the dashboard's job editor: documents, routes and strings run through the C++ job code
(build/job-vectors, from job_vectors.cpp), so test_job_editor.js can hold the editor's JavaScript port to the same answers.
Usage: python3 job_vectors.py build/job-vectors OUT.json"""
import copy
import json
import subprocess
import sys


def run(tool, request):
    done = subprocess.run([tool], input=json.dumps(request), capture_output=True, text=True, check=True)
    return json.loads(done.stdout)


def route_points(n, step=7.5, y=0.0):
    return [[100.5 + i * step, y + (i % 3) * 0.5, -40.25 + i * step * 0.5] for i in range(n)]


def put(doc, path, value):
    d = copy.deepcopy(doc)
    cur = d
    for key in path[:-1]:
        cur = cur[key]
    cur[path[-1]] = value
    return d


def drop(doc, path):
    d = copy.deepcopy(doc)
    cur = d
    for key in path[:-1]:
        cur = cur[key]
    del cur[path[-1]]
    return d


def main(tool, out_path):
    routes = [route_points(2), route_points(3), route_points(40), route_points(300), route_points(301),
              [[0, 0, 0], [0, 0, 0]], [[0, 0, 0], [0.1, 0, 0.1]], [[-5.55, 3.33, -7.77], [-1200.5, 90.25, 800.75], [3000, -20, 1.5]],
              [[0, 0, 0], [100001, 0, 0]], [[0, 0, 0]], route_points(150, 1.25), [[-0.05, -0.05, -0.05], [-0.04, 0.2, 0.3]]]
    first = run(tool, {"docs": [], "routes": routes, "pastes": [], "decodes": []})
    dsr = [r["dsr1"] for r in first["routes"] if r["ok"]]
    line = dsr[1]   # three points
    longer = dsr[2]
    minimal = {"format": 1, "name": "Minimal", "start": {"at": [0, 0, 0]},
               "stages": [{"id": "s1", "objectives": [{"reach": ["c1"]}]}], "checkpoints": [{"id": "c1", "at": [10, 0, 0]}]}
    full = {
        "format": 2, "id": "abcdefghij12", "version": 3, "author": {"key": "ed25519-" + "ab" * 32, "name": "Ann"},
        "forked_from": {"id": "local-0123abcd", "version": 2, "author": {"key": "ed25519-" + "cd" * 32, "name": "Bob"}},
        "name": "Mountain express", "text": "Two cases over the pass. A catcher waits at the top.",
        "kind": "player", "content": None, "modes": ["hostile", "coop", "race"], "team": {"min": 2, "max": 6},
        "start": {"at": [1520.1, 210.5, -880.25], "radius": 12, "cases": 2, "give": [{"item": "resins", "count": 2}], "countdown": False},
        "route": {"points": longer, "width": 5, "must_follow": True, "grace": 7},
        "checkpoints": [{"id": "c1", "at": [1610, 260, -950], "radius": 8, "name": "Ridge"},
                        {"id": "c2", "at": [1700.126, 410, -1010], "radius": 12, "name": "Pass"}, {"id": "c3", "at": [1, 2, 3]}],
        "areas": [{"id": "a1", "circle": {"at": [1690, 400, -1000], "radius": 40}},
                  {"id": "a2", "polygon": [[1500, -900], [1540, -880], [1530, -840.5]], "y": [150, 260]},
                  {"id": "a3", "polygon": [[0, 0], [10, 0], [10, 10], [0, 10]], "y": None}],
        "stages": [{"id": "s1", "objectives": [{"reach": ["c1", "c2"], "order": True}, {"follow": True}]},
                   {"id": "s2", "any": True, "objectives": [{"defeat": "t1"}, {"survive": {"seconds": 60, "in": "a1"}},
                                                           {"hold": {"area": "a1", "players": 2, "seconds": 30}}]},
                   {"id": "s3", "objectives": [{"deliver": {"cases": 2, "to": "finish"}}, {"deliver": {"cases": 1, "to": "c3"}}]}],
        "finish": {"at": [1850, 300, -1200], "radius": 10},
        "restrictions": [{"rule": "corridor", "on": "warn"}, {"rule": "no_vehicles", "on": "fail"}, {"rule": "time_limit", "seconds": 1200, "on": "penalty", "penalty": 30},
                         {"rule": "min_cases", "cases": 2, "who": "team"}, {"rule": "no_death", "who": "each"}, {"rule": "no_down"}, {"rule": "no_caught"}, {"rule": "no_fast_travel"}],
        "triggers": [{"id": "t1", "when": {"enter": "a1"}, "who": "first", "once": True,
                      "do": [{"message": "Something is coming."}, {"boss_trap": {"boss": "octopus", "at": [1690, 400, -1000]}, "where": "one"}]},
                     {"id": "t2", "when": {"checkpoint": "c1"}, "who": "each", "once": False, "every": 30, "do": [{"rain": {"seconds": 120}, "where": "team"}]},
                     {"id": "t3", "when": {"leave": "a2"}, "do": [{"alarm": True}, {"mules_to": {"east": 20}}, {"mule_trap": {"count": 3, "at": [1, 2, 3]}}]},
                     {"id": "t4", "when": {"stage": "s2", "at": "end"}, "do": [{"stage": "s3"}, {"succeed": "Done"}, {"fail": "Lost"}]},
                     {"id": "t5", "when": {"after": 90, "since": "stage"}, "who": "all", "do": [{"marker": {"at": [5, 6, 7], "seconds": 40}}]},
                     {"id": "t6", "when": {"down": True}, "who": "team", "do": [{"message": "Down"}]},
                     {"id": "t7", "when": {"caught": True}, "do": [{"arena": {"replay": 289}}]},
                     {"id": "t8", "when": {"cases_below": 2}, "do": [{"catcher": True}]},
                     {"id": "t9", "when": {"stage": "s1"}, "do": [{"spawn": {"kind": "mule", "count": 4, "at": [10, 0, 10], "behaviour": "hold", "spread": 12}}]},
                     {"id": "t10", "when": {"after": 5}, "do": [{"spawn": {"kind": "gazer", "count": 8, "at": [10, 0, 10]}}]}],
        "pvp": {"actions": ["battery", "shove"], "friendly_fire": False}}
    docs = []

    def case(name, doc, note=""):
        docs.append({"name": name, "doc": doc if isinstance(doc, str) else json.dumps(doc), "note": note})

    case("minimal", minimal)
    case("full", full)
    case("defaults", {"format": 1, "name": "x", "start": {"at": [1, 2, 3]}, "stages": [{"id": "s1", "objectives": [{"follow": True}]}], "route": {"points": line}})
    case("reordered keys", {"stages": minimal["stages"], "checkpoints": minimal["checkpoints"], "start": {"at": [0, 0, 0]}, "name": "Reordered", "format": 1})
    case("local id only", put(minimal, ["id"], "local-0123abcd"))
    case("quarter metres", put(minimal, ["start", "at"], [0.1, -0.125, 12.3750001]))
    case("negative zero", put(minimal, ["start", "at"], [-0.0, -0.1, 0.12]))
    case("world edge", put(minimal, ["start", "at"], [200000, -200000, 199999.9]))
    case("route 40", {"format": 1, "name": "Line", "start": {"at": [100.5, 0, -40.25]}, "route": {"points": longer, "width": 3, "must_follow": False, "grace": 0},
                       "stages": [{"id": "s1", "objectives": [{"follow": True}]}], "restrictions": [{"rule": "no_vehicles"}]})
    case("polygons", {"format": 1, "name": "Poly", "start": {"at": [0, 0, 0]}, "stages": [{"id": "s1", "objectives": [{"survive": {"seconds": 5}}]}],
                      "areas": [{"id": "a1", "polygon": [[0, 0], [10.2, 0], [5, 8]], "y": [-5.5, 12]},
                                {"id": "a2", "polygon": [[x * 3, (x % 5) * 2] for x in range(32)]}]})
    case("format 3 paths", {"format": 3, "name": "Paths", "start": {"at": [0, 0, 0]},
                            "paths": [{"id": "r1", "points": line, "mode": "pingpong"}, {"id": "r2", "points": longer}],
                            "stages": [{"id": "s1", "objectives": [{"survive": {"seconds": 5, "in": None}}]}]})
    case("format 3 cleared", {"format": 3, "name": "Cleared", "start": {"at": [0, 0, 0]},
                              "stages": [{"id": "s1", "objectives": [{"defeat": "t1"}]}],
                              "triggers": [{"id": "t1", "when": {"after": 1}, "do": [{"spawn": {"kind": "soldier", "count": 2, "at": [0, 0, 0]}}]},
                                           {"id": "t2", "when": {"cleared": "t1"}, "do": [{"message": "Done"}]}]})
    for kind in ("titan", "whale", "octopus", "quad", "ghost", "gazer", "jellyfish", "btarea", "hands", "mule", "demens", "mule_friendly", "soldier", "higgs", "cliff", "gun_demens", "launcher_vn"):
        case("spawn " + kind, {"format": 2, "name": "Spawn", "start": {"at": [0, 0, 0]}, "stages": [{"id": "s1", "objectives": [{"survive": {"seconds": 5}}]}],
                               "triggers": [{"id": "t1", "when": {"after": 1}, "do": [{"spawn": {"kind": kind, "count": 1, "at": [3, 0, 4],
                                                                                              "spread": 20 if kind == "btarea" else 6}}]}]})

    # Every limit of the format, one bad value at a time, on top of the full job (so a reference or format rule shows too).
    def bad(name, doc):
        case("bad: " + name, doc)

    bad("format 0", put(minimal, ["format"], 0)); case("format 4", put(minimal, ["format"], 4)); bad("format 5", put(minimal, ["format"], 5)); bad("format text", put(minimal, ["format"], "1"))
    bad("format fraction", put(minimal, ["format"], 1.5))
    bad("no name", drop(minimal, ["name"])); bad("no stages", drop(minimal, ["stages"])); bad("no start", drop(minimal, ["start"])); bad("no format", drop(minimal, ["format"]))
    bad("unknown field", put(minimal, ["colour"], 1)); bad("unknown nested", put(minimal, ["start", "colour"], 1))
    bad("name empty", put(minimal, ["name"], "")); bad("name 49", put(minimal, ["name"], "x" * 49)); bad("name edge space", put(minimal, ["name"], " x"))
    bad("name end space", put(minimal, ["name"], "x ")); case("name accent", put(minimal, ["name"], "café")); bad("name control", put(minimal, ["name"], "a\tb"))
    bad("name number", put(minimal, ["name"], 5))
    case("name Russian", put(minimal, ["name"], "Доставка через горы")); case("name Chinese 48", put(minimal, ["name"], "送" * 48)); bad("name Chinese 49", put(minimal, ["name"], "送" * 49))
    case("text Korean and a sign", put(minimal, ["text"], "산을 넘어 두 개 배송 😀")); bad("name without a width", put(minimal, ["name"], "a\u200bb")); bad("name turned round", put(minimal, ["name"], "\u202eabc"))
    bad("name private sign", put(minimal, ["name"], "\ue001")); case("author name Japanese", put(minimal, ["author"], {"key": "k", "name": "配達人"}))
    case("name 48", put(minimal, ["name"], "n" * 48)); case("text 280", put(minimal, ["text"], "t" * 280)); bad("text 281", put(minimal, ["text"], "t" * 281))
    case("text quote and backslash", put(minimal, ["text"], 'He said "go" \\ now'))
    bad("id short", put(minimal, ["id"], "abc")); bad("id upper", put(minimal, ["id"], "ABCDEFGHIJ12")); bad("id local upper", put(minimal, ["id"], "local-0123ABCD"))
    bad("id number", put(minimal, ["id"], 12))
    bad("version 0", put(minimal, ["version"], 0)); bad("version big", put(minimal, ["version"], 1000001)); case("version max", put(minimal, ["version"], 1000000))
    bad("author no name", put(minimal, ["author"], {"key": "k"})); bad("author key long", put(minimal, ["author"], {"key": "k" * 129, "name": "A"}))
    bad("author name 25", put(minimal, ["author"], {"key": "k", "name": "n" * 25})); case("author name 24", put(minimal, ["author"], {"key": "k", "name": "n" * 24}))
    bad("fork no author", put(minimal, ["forked_from"], {"id": "local-0123abcd", "version": 1})); bad("fork id", put(minimal, ["forked_from"], {"id": "x", "version": 1, "author": {"key": "k", "name": "A"}}))
    bad("kind story", put(minimal, ["kind"], "story")); bad("kind other", put(minimal, ["kind"], "npc")); bad("content player", put(minimal, ["content"], {"catalogue": "x", "entry": "y"}))
    case("kind player", put(put(minimal, ["kind"], "player"), ["content"], None))
    bad("modes empty", put(minimal, ["modes"], [])); bad("modes four", put(minimal, ["modes"], ["coop", "race", "hostile", "coop"])); bad("modes twice", put(minimal, ["modes"], ["coop", "coop"]))
    bad("modes unknown", put(minimal, ["modes"], ["tag"])); bad("modes text", put(minimal, ["modes"], "coop")); case("modes hostile only", put(minimal, ["modes"], ["hostile"]))
    bad("team min 0", put(minimal, ["team"], {"min": 0})); bad("team max 33", put(minimal, ["team"], {"max": 33})); bad("team inverted", put(minimal, ["team"], {"min": 5, "max": 4}))
    case("team 32", put(minimal, ["team"], {"min": 32, "max": 32})); bad("team unknown", put(minimal, ["team"], {"size": 3}))
    bad("start null", put(minimal, ["start"], None)); bad("start no at", put(minimal, ["start"], {"radius": 10})); bad("start radius 1", put(minimal, ["start", "radius"], 1))
    bad("start radius 51", put(minimal, ["start", "radius"], 51)); case("start radius 50", put(minimal, ["start", "radius"], 50)); case("start radius 2", put(minimal, ["start", "radius"], 2))
    bad("start radius fraction", put(minimal, ["start", "radius"], 10.5)); bad("start cases 41", put(minimal, ["start", "cases"], 41)); case("start cases 40", put(minimal, ["start", "cases"], 40))
    bad("start at 2", put(minimal, ["start", "at"], [1, 2])); bad("start at text", put(minimal, ["start", "at"], ["1", 2, 3])); bad("start at far", put(minimal, ["start", "at"], [200001, 0, 0]))
    bad("start countdown text", put(minimal, ["start", "countdown"], "yes"))
    bad("give 5", put(minimal, ["start", "give"], [{"item": "resins"}] * 5)); case("give 4", put(minimal, ["start", "give"], [{"item": "resins", "count": 10}] * 4)); bad("give 41", put(minimal, ["start", "give"], [{"item": "resins", "count": 20}, {"item": "metals", "count": 20}, {"item": "ceramics"}]))
    case("give metals", put(minimal, ["start", "give"], [{"item": "metals", "count": 3}, {"item": "resins_small", "count": 20}])); bad("give arms", put(minimal, ["start", "give"], [{"item": "rifle"}])); bad("give a number", put(minimal, ["start", "give"], [{"item": 3}]))
    bad("give item", put(minimal, ["start", "give"], [{"item": "gold"}])); bad("give count 21", put(minimal, ["start", "give"], [{"item": "resins", "count": 21}]))
    bad("give count 0", put(minimal, ["start", "give"], [{"item": "resins", "count": 0}])); bad("give no item", put(minimal, ["start", "give"], [{"count": 1}]))
    bad("route no points", put(minimal, ["route"], {"width": 5})); bad("route points junk", put(minimal, ["route"], {"points": "DSR1-AAAA"}))
    bad("route points other", put(minimal, ["route"], {"points": "hello"})); bad("route width 1", put(minimal, ["route"], {"points": line, "width": 1}))
    bad("route width 101", put(minimal, ["route"], {"points": line, "width": 101})); case("route width 100", put(minimal, ["route"], {"points": line, "width": 100}))
    bad("route grace 61", put(minimal, ["route"], {"points": line, "grace": 61})); bad("route must_follow text", put(minimal, ["route"], {"points": line, "must_follow": 1}))
    case("route lower case", put(minimal, ["route"], {"points": line.lower(), "width": 5}))
    case("route spaced", put(minimal, ["route"], {"points": " " + line + "\n", "width": 5}))
    bad("route crc", put(minimal, ["route"], {"points": line[:-1] + ("0" if line[-1] != "0" else "1")}))
    bad("route DST1", put(minimal, ["route"], {"points": "DST1-" + line[5:]}))
    bad("route truncated", put(minimal, ["route"], {"points": line[:-6]}))
    bad("paths format 1", put(minimal, ["paths"], [{"id": "r1", "points": line}])); bad("paths 17", put(put(minimal, ["format"], 3), ["paths"], [{"id": "r%d" % i, "points": line} for i in range(17)]))
    bad("path mode", put(put(minimal, ["format"], 3), ["paths"], [{"id": "r1", "points": line, "mode": "random"}])); bad("path no points", put(put(minimal, ["format"], 3), ["paths"], [{"id": "r1"}]))
    case("paths 16", put(put(minimal, ["format"], 3), ["paths"], [{"id": "r%d" % i, "points": line} for i in range(16)]))
    bad("checkpoints 201", put(minimal, ["checkpoints"], [{"id": "p%d" % i, "at": [0, 0, 0]} for i in range(201)]))
    cps = [{"id": "p%d" % i, "at": [i, 0, 0]} for i in range(200)]
    case("checkpoints 200", put(put(minimal, ["checkpoints"], cps), ["stages"], [{"id": "s1", "objectives": [{"reach": [c["id"] for c in cps]}]}]))
    bad("checkpoint no at", put(minimal, ["checkpoints"], [{"id": "c1"}])); bad("checkpoint id caps", put(minimal, ["checkpoints"], [{"id": "C1", "at": [0, 0, 0]}]))
    bad("checkpoint id 17", put(minimal, ["checkpoints"], [{"id": "c" * 17, "at": [0, 0, 0]}])); case("checkpoint id 16", put(put(minimal, ["checkpoints"], [{"id": "c" * 16, "at": [0, 0, 0]}]), ["stages"], [{"id": "s1", "objectives": [{"reach": ["c" * 16]}]}]))
    bad("checkpoint id empty", put(minimal, ["checkpoints"], [{"id": "", "at": [0, 0, 0]}])); bad("checkpoint id start", put(minimal, ["checkpoints"], [{"id": "start", "at": [0, 0, 0]}]))
    bad("checkpoint id finish", put(minimal, ["checkpoints"], [{"id": "finish", "at": [0, 0, 0]}])); bad("checkpoint id twice", put(minimal, ["checkpoints"], [{"id": "c1", "at": [0, 0, 0]}, {"id": "c1", "at": [1, 0, 0]}]))
    bad("checkpoint id as stage", put(minimal, ["checkpoints"], [{"id": "s1", "at": [0, 0, 0]}])); bad("checkpoint radius 1", put(minimal, ["checkpoints"], [{"id": "c1", "at": [0, 0, 0], "radius": 1}]))
    bad("checkpoint radius 51", put(minimal, ["checkpoints"], [{"id": "c1", "at": [0, 0, 0], "radius": 51}])); bad("checkpoint name 49", put(minimal, ["checkpoints"], [{"id": "c1", "at": [0, 0, 0], "name": "n" * 49}]))
    case("checkpoint name empty", put(minimal, ["checkpoints"], [{"id": "c1", "at": [0, 0, 0], "name": ""}]))
    area_doc = lambda a: put(minimal, ["areas"], a)
    bad("areas 65", area_doc([{"id": "a%d" % i, "circle": {"at": [0, 0, 0], "radius": 5}} for i in range(65)]))
    case("areas 64", area_doc([{"id": "a%d" % i, "circle": {"at": [0, 0, 0], "radius": 5}} for i in range(64)]))
    bad("area no id", area_doc([{"circle": {"at": [0, 0, 0], "radius": 5}}])); bad("area neither", area_doc([{"id": "a1"}]))
    bad("area both", area_doc([{"id": "a1", "circle": {"at": [0, 0, 0], "radius": 5}, "polygon": [[0, 0], [1, 0], [0, 1]]}]))
    bad("circle radius 1", area_doc([{"id": "a1", "circle": {"at": [0, 0, 0], "radius": 1}}])); bad("circle radius 501", area_doc([{"id": "a1", "circle": {"at": [0, 0, 0], "radius": 501}}]))
    case("circle radius 500", area_doc([{"id": "a1", "circle": {"at": [0, 0, 0], "radius": 500}}])); case("circle radius 2", area_doc([{"id": "a1", "circle": {"at": [0, 0, 0], "radius": 2}}]))
    bad("circle no radius", area_doc([{"id": "a1", "circle": {"at": [0, 0, 0]}}])); bad("circle with y", area_doc([{"id": "a1", "circle": {"at": [0, 0, 0], "radius": 5}, "y": [0, 1]}]))
    bad("polygon 2", area_doc([{"id": "a1", "polygon": [[0, 0], [1, 0]]}])); bad("polygon 33", area_doc([{"id": "a1", "polygon": [[i, i * i % 7] for i in range(33)]}]))
    case("polygon 3", area_doc([{"id": "a1", "polygon": [[0, 0], [1, 0], [0, 1]]}])); bad("polygon corner 3", area_doc([{"id": "a1", "polygon": [[0, 0, 0], [1, 0], [0, 1]]}]))
    bad("polygon corner text", area_doc([{"id": "a1", "polygon": [["a", 0], [1, 0], [0, 1]]}])); bad("polygon far", area_doc([{"id": "a1", "polygon": [[0, 0], [300000, 0], [0, 1]]}]))
    bad("band inverted", area_doc([{"id": "a1", "polygon": [[0, 0], [1, 0], [0, 1]], "y": [5, 1]}])); bad("band equal", area_doc([{"id": "a1", "polygon": [[0, 0], [1, 0], [0, 1]], "y": [5, 5]}]))
    bad("band 3", area_doc([{"id": "a1", "polygon": [[0, 0], [1, 0], [0, 1]], "y": [1, 2, 3]}])); case("band negative", area_doc([{"id": "a1", "polygon": [[0, 0], [1, 0], [0, 1]], "y": [-50, -10]}]))
    bad("band rounds to equal", area_doc([{"id": "a1", "polygon": [[0, 0], [1, 0], [0, 1]], "y": [1.01, 1.02]}]))
    bad("stages 33", put(minimal, ["stages"], [{"id": "s%d" % i, "objectives": [{"reach": ["c1"]}]} for i in range(33)]))
    case("stages 32", put(minimal, ["stages"], [{"id": "s%d" % i, "objectives": [{"reach": ["c1"]}]} for i in range(32)]))
    bad("stages empty", put(minimal, ["stages"], [])); bad("stage no objectives", put(minimal, ["stages"], [{"id": "s1", "objectives": []}]))
    bad("objectives 9", put(minimal, ["stages"], [{"id": "s1", "objectives": [{"reach": ["c1"]}] * 9}])); case("objectives 8", put(minimal, ["stages"], [{"id": "s1", "objectives": [{"reach": ["c1"]}] * 8}]))
    bad("stage any text", put(minimal, ["stages"], [{"id": "s1", "any": "yes", "objectives": [{"reach": ["c1"]}]}]))
    obj = lambda o: put(minimal, ["stages"], [{"id": "s1", "objectives": [o]}])
    bad("reach empty", obj({"reach": []})); bad("reach unknown cp", obj({"reach": ["zz"]})); bad("reach by", obj({"reach": ["c1"], "by": "some"})); bad("reach order text", obj({"reach": ["c1"], "order": "yes"}))
    case("reach all unordered", obj({"reach": ["c1", "c1"], "order": False, "by": "all"}))
    bad("follow without route", obj({"follow": True})); bad("follow false", put(obj({"follow": False}), ["route"], {"points": line}))
    bad("deliver no cases", obj({"deliver": {"to": "finish"}})); bad("deliver finish without finish", obj({"deliver": {"cases": 2}})); bad("deliver cases 41", put(obj({"deliver": {"cases": 41}}), ["finish"], {"at": [1, 1, 1]}))
    bad("deliver cases 0", put(obj({"deliver": {"cases": 0}}), ["finish"], {"at": [1, 1, 1]})); bad("deliver unknown cp", obj({"deliver": {"cases": 1, "to": "zz"}}))
    case("deliver to cp", obj({"deliver": {"cases": 1, "to": "c1"}})); case("deliver to finish", put(obj({"deliver": {"cases": 40}}), ["finish"], {"at": [1, 1, 1], "radius": 50}))
    case("deliver each", obj({"deliver": {"cases": 3, "to": "c1", "each": True}})); case("deliver together said", obj({"deliver": {"cases": 3, "to": "c1", "each": False}})); case("deliver with care", obj({"deliver": {"cases": 3, "to": "c1", "condition": 80}})); case("deliver care each", obj({"deliver": {"cases": 3, "to": "c1", "each": True, "condition": 1}})); case("deliver care none", obj({"deliver": {"cases": 3, "to": "c1", "condition": 0}})); bad("deliver care too much", obj({"deliver": {"cases": 3, "to": "c1", "condition": 101}})); bad("deliver care text", obj({"deliver": {"cases": 3, "to": "c1", "condition": "80"}})); bad("deliver each text", obj({"deliver": {"cases": 3, "to": "c1", "each": "yes"}}))
    bad("defeat unknown", obj({"defeat": "t9"})); bad("defeat message trigger", put(put(obj({"defeat": "t1"}), ["triggers"], [{"id": "t1", "when": {"after": 1}, "do": [{"message": "hi"}]}]), ["format"], 1))
    bad("defeat spawn format 2", put(put(obj({"defeat": "t1"}), ["triggers"], [{"id": "t1", "when": {"after": 1}, "do": [{"spawn": {"kind": "mule", "count": 1, "at": [0, 0, 0]}}]}]), ["format"], 2))
    case("defeat boss trap", put(obj({"defeat": "t1"}), ["triggers"], [{"id": "t1", "when": {"after": 1}, "do": [{"boss_trap": {"boss": "catcher", "at": [0, 0, 0]}}]}]))
    bad("survive no seconds", obj({"survive": {}})); bad("survive 0", obj({"survive": {"seconds": 0}})); bad("survive 43201", obj({"survive": {"seconds": 43201}}))
    case("survive 43200", obj({"survive": {"seconds": 43200, "in": None}})); bad("survive area", obj({"survive": {"seconds": 5, "in": "a9"}}))
    bad("hold no area", obj({"hold": {"seconds": 5}})); bad("hold unknown area", obj({"hold": {"area": "a9", "seconds": 5}}))
    ha = put(minimal, ["areas"], [{"id": "a1", "circle": {"at": [0, 0, 0], "radius": 5}}])
    case("hold ok", put(ha, ["stages"], [{"id": "s1", "objectives": [{"hold": {"area": "a1", "players": 8, "seconds": 5}}]}]))
    bad("hold too many", put(ha, ["stages"], [{"id": "s1", "objectives": [{"hold": {"area": "a1", "players": 9, "seconds": 5}}]}]))
    bad("hold players 0", put(ha, ["stages"], [{"id": "s1", "objectives": [{"hold": {"area": "a1", "players": 0, "seconds": 5}}]}]))
    bad("objective story", obj({"story": True})); bad("objective custom", obj({"custom": True})); bad("objective unknown", obj({"dance": True})); bad("objective empty", obj({})); bad("objective text", obj("reach"))
    bad("objective two kinds", obj({"reach": ["c1"], "follow": True}))
    bad("finish no at", put(minimal, ["finish"], {"radius": 5})); bad("finish radius 1", put(minimal, ["finish"], {"at": [0, 0, 0], "radius": 1}))
    case("finish null", put(minimal, ["finish"], None))
    rs = lambda r: put(minimal, ["restrictions"], r)
    bad("restrictions 17", rs([{"rule": "no_vehicles"}] * 17)); bad("rule unknown", rs([{"rule": "fly"}])); bad("rule phase 2", rs([{"rule": "night"}])); bad("rule twice", rs([{"rule": "no_death"}, {"rule": "no_death"}]))
    bad("rule no name", rs([{"on": "fail"}])); bad("rule on", rs([{"rule": "no_death", "on": "maybe"}])); bad("rule who", rs([{"rule": "no_death", "who": "all"}]))
    bad("rule corridor no route", rs([{"rule": "corridor"}])); case("rule corridor", put(rs([{"rule": "corridor"}]), ["route"], {"points": line}))
    bad("rule corridor no follow", put(rs([{"rule": "corridor"}]), ["route"], {"points": line, "must_follow": False}))
    bad("time_limit none", rs([{"rule": "time_limit"}])); bad("time_limit 0", rs([{"rule": "time_limit", "seconds": 0}])); bad("time_limit 43201", rs([{"rule": "time_limit", "seconds": 43201}]))
    case("time_limit max", rs([{"rule": "time_limit", "seconds": 43200}])); bad("time_limit cases", rs([{"rule": "time_limit", "seconds": 5, "cases": 2}]))
    bad("min_cases none", rs([{"rule": "min_cases"}])); bad("min_cases 41", rs([{"rule": "min_cases", "cases": 41}])); case("min_cases 40", rs([{"rule": "min_cases", "cases": 40}]))
    bad("penalty none", rs([{"rule": "no_death", "on": "penalty"}])); bad("penalty 0", rs([{"rule": "no_death", "on": "penalty", "penalty": 0}]))
    bad("penalty 3601", rs([{"rule": "no_death", "on": "penalty", "penalty": 3601}])); case("penalty 3600", rs([{"rule": "no_death", "on": "penalty", "penalty": 3600}]))
    bad("penalty on fail", rs([{"rule": "no_death", "on": "fail", "penalty": 5}]))
    for i, rule in enumerate(("no_vehicles", "no_death", "no_down", "no_caught", "no_fast_travel")):
        case("rule " + rule, rs([{"rule": rule, "on": ["warn", "fail", "penalty"][i % 3], "who": "team", **({"penalty": 9} if i % 3 == 2 else {})}]))
    tg = lambda t: put(put(ha, ["format"], 3), ["triggers"], t)
    ok_when = [{"enter": "a1"}, {"leave": "a1"}, {"checkpoint": "c1"}, {"stage": "s1"}, {"stage": "s1", "at": "end"}, {"stage": "s1", "at": "start"}, {"after": 0}, {"after": 43200, "since": "stage"},
               {"down": True}, {"caught": True}, {"cases_below": 1}, {"cases_below": 40}]
    for w in ok_when:
        case("when " + json.dumps(w), tg([{"id": "t1", "when": w, "do": [{"message": "m"}]}]))
    for w in [{"enter": "zz"}, {"leave": "c1"}, {"checkpoint": "a1"}, {"stage": "zz"}, {"stage": "s1", "at": "middle"}, {"after": -1}, {"after": 43201}, {"after": 5, "since": "never"},
              {"down": False}, {"down": True, "caught": True}, {"cases_below": 0}, {"cases_below": 41}, {"damage_above": 50}, {"enter": "a1", "leave": "a1"}, {}, {"hover": 1}, "x",
              {"cleared": "t1"}, {"cleared": "t9"}]:
        bad("when " + json.dumps(w), tg([{"id": "t1", "when": w, "do": [{"message": "m"}]}]))
    case("when cleared", put(tg([{"id": "t1", "when": {"after": 1}, "do": [{"spawn": {"kind": "mule", "count": 1, "at": [0, 0, 0]}}]}, {"id": "t2", "when": {"cleared": "t1"}, "do": [{"message": "m"}]}]), ["format"], 3))
    two = [{"id": "t1", "when": {"after": 1}, "do": [{"spawn": {"kind": "mule", "count": 1, "at": [0, 0, 0]}}]}, {"id": "t2", "when": {"after": 5}, "also": [{"cleared": "t1"}], "do": [{"message": "m"}]}]
    case("also", put(tg(two), ["format"], 3))
    bad("also not once", put(tg([two[0], dict(two[1], once=False, every=10)]), ["format"], 3)); bad("also empty", put(tg([two[0], dict(two[1], also=[])]), ["format"], 3))
    bad("also down", put(tg([two[0], dict(two[1], also=[{"down": True}])]), ["format"], 3)); bad("also itself", put(tg([two[0], dict(two[1], also=[{"cleared": "t2"}])]), ["format"], 3))
    do = lambda a: tg([{"id": "t1", "when": {"after": 1}, "do": [a]}])
    for a in [{"song": 21}, {"song": 0, "where": "team"}, {"song": 999}]: case("song " + json.dumps(a), do(a))
    for a in [{"song": 1000}, {"song": -1}, {"song": "21"}, {"song": 1.5}]: bad("song " + json.dumps(a), do(a))
    for a in [{"light": {"to": "night"}}, {"light": {"to": "own", "seconds": 0}, "where": "team"}, {"light": {"seconds": 120, "to": "a-light-to-come"}}]: case("light " + json.dumps(a), do(a))
    for a in [{"light": "night"}, {"light": {}}, {"light": {"to": "Night"}}, {"light": {"to": ""}}, {"light": {"to": "night", "seconds": 121}}, {"light": {"to": "night", "seconds": -1}}, {"light": {"to": "night", "over": 3}}]: bad("light " + json.dumps(a), do(a))
    several = lambda **k: tg([{"id": "t1", "when": {"near": 100}, **k, "do": [{"spawn": {"kind": "mule", "count": 1, "at": [0, 0, 0]}}, {"message": "m"}, {"spawn": {"kind": "soldier", "count": 1, "at": [0, 0, 9]}}]}])
    case("pick", put(several(pick=True), ["format"], 3)); case("pick off", put(several(pick=False), ["format"], 3)); bad("pick text", put(several(pick="yes"), ["format"], 3)); bad("pick again", put(several(pick=True, once=False, every=30), ["format"], 3))
    bad("pick of one", put(tg([dict(two[0], pick=True)]), ["format"], 3))
    some = lambda n: tg([two[0], {"id": "t2", "when": {"cleared": "t1", "beaten": n}, "do": [{"message": "m"}]}])
    case("beaten", put(some(2), ["format"], 3)); bad("beaten none", put(some(0), ["format"], 3)); bad("beaten text", put(some("2"), ["format"], 3))
    bad("cleared format 2", put(tg([{"id": "t1", "when": {"after": 1}, "do": [{"spawn": {"kind": "mule", "count": 1, "at": [0, 0, 0]}}]}, {"id": "t2", "when": {"cleared": "t1"}, "do": [{"message": "m"}]}]), ["format"], 2))
    bad("triggers 501", tg([{"id": "t%d" % i, "when": {"after": 1}, "do": [{"message": "m"}]} for i in range(501)]))
    case("triggers 500", tg([{"id": "t%d" % i, "when": {"after": 1}, "do": [{"message": "m"}]} for i in range(500)]))
    bad("trigger no do", tg([{"id": "t1", "when": {"after": 1}}])); bad("trigger no when", tg([{"id": "t1", "do": [{"message": "m"}]}])); bad("trigger no id", tg([{"when": {"after": 1}, "do": [{"message": "m"}]}]))
    bad("trigger who", tg([{"id": "t1", "when": {"after": 1}, "who": "some", "do": [{"message": "m"}]}])); bad("trigger every with once", tg([{"id": "t1", "when": {"after": 1}, "every": 30, "do": [{"message": "m"}]}]))
    bad("trigger not once no every", tg([{"id": "t1", "when": {"after": 1}, "once": False, "do": [{"message": "m"}]}])); bad("trigger every 9", tg([{"id": "t1", "when": {"after": 1}, "once": False, "every": 9, "do": [{"message": "m"}]}]))
    case("trigger every 10", tg([{"id": "t1", "when": {"after": 1}, "once": False, "every": 10, "do": [{"message": "m"}]}])); case("trigger every 3600", tg([{"id": "t1", "when": {"after": 1}, "once": False, "every": 3600, "do": [{"message": "m"}]}]))
    bad("trigger every 3601", tg([{"id": "t1", "when": {"after": 1}, "once": False, "every": 3601, "do": [{"message": "m"}]}]))
    bad("trigger do empty", tg([{"id": "t1", "when": {"after": 1}, "do": []}])); bad("trigger do 9", tg([{"id": "t1", "when": {"after": 1}, "do": [{"message": "m"}] * 9}]))
    case("trigger do 8", tg([{"id": "t1", "when": {"after": 1}, "do": [{"message": "m"}] * 8}]))
    act = lambda a: tg([{"id": "t1", "when": {"after": 1}, "do": [a]}])
    good = [{"message": "m" * 120}, {"marker": {"at": [1, 2, 3]}}, {"marker": {"at": [1, 2, 3], "seconds": 5}}, {"marker": {"at": [1, 2, 3], "seconds": 600}}, {"rain": {"seconds": 10}}, {"rain": {"seconds": 600}},
            {"alarm": True}, {"catcher": True}, {"mules_to": {"east": 1}}, {"mules_to": {"east": 50}}, {"boss_trap": {"boss": "catcher", "at": [1, 2, 3]}}, {"boss_trap": {"boss": "cliff", "at": [1, 2, 3]}},
            {"boss_trap": {"boss": "titan", "at": [1, 2, 3]}, "where": "team"}, {"mule_trap": {"count": 1, "at": [1, 2, 3]}}, {"mule_trap": {"count": 8, "at": [1, 2, 3]}}, {"arena": {"replay": 287}}, {"arena": {"replay": 298}},
            {"succeed": "yes"}, {"fail": "no"}, {"stage": "s1"}, {"message": "m", "where": "one"}, {"message": "m", "where": "team"}]
    for a in good:
        case("action " + json.dumps(a)[:60], act(a))
    for a in [{"message": ""}, {"message": "m" * 121}, {"message": 5}, {"message": " m"}, {"marker": {}}, {"marker": {"at": [1, 2, 3], "seconds": 4}}, {"marker": {"at": [1, 2, 3], "seconds": 601}}, {"marker": {"at": [1, 2]}},
              {"rain": {"seconds": 9}}, {"rain": {"seconds": 601}}, {"rain": {}}, {"alarm": False}, {"alarm": 1}, {"catcher": "yes"}, {"mules_to": {"east": 0}}, {"mules_to": {"east": 51}}, {"mules_to": {}},
              {"boss_trap": {"boss": "dragon", "at": [1, 2, 3]}}, {"boss_trap": {"boss": "titan"}}, {"mule_trap": {"count": 0, "at": [1, 2, 3]}}, {"mule_trap": {"count": 9, "at": [1, 2, 3]}}, {"mule_trap": {"count": 1}},
              {"arena": {"replay": 286}}, {"arena": {"replay": 299}}, {"arena": {}}, {"succeed": ""}, {"fail": 5}, {"stage": "zz"}, {"stage": "S1"}, {"message": "m", "where": "everyone"}, {"message": "m", "colour": "red"},
              {"message": "m", "alarm": True}, {"weather": {"kind": "rain"}}, {"time": {"hour": 5}}, {"spawn_mules": {}}, {"bt_area": {}}, {"spawn_boss": {}}, {"spawn_vehicle": {}}, {"dance": True}, {}, "x"]:
        bad("action " + json.dumps(a)[:60], act(a))
    sp = lambda p: put(minimal, ["triggers"], [{"id": "t1", "when": {"after": 1}, "do": [{"spawn": p}]}])
    s2 = lambda p, f=2: put(sp(p), ["format"], f)
    bad("spawn format 1", sp({"kind": "mule", "count": 1, "at": [0, 0, 0]})); bad("spawn no kind", s2({"count": 1, "at": [0, 0, 0]})); bad("spawn unknown kind", s2({"kind": "dragon", "count": 1, "at": [0, 0, 0]}))
    bad("spawn kind number", s2({"kind": 3, "count": 1, "at": [0, 0, 0]})); bad("spawn count 0", s2({"kind": "mule", "count": 0, "at": [0, 0, 0]})); bad("spawn count 8193", s2({"kind": "mule", "count": 8193, "at": [0, 0, 0]}))
    case("spawn count 8192", s2({"kind": "mule", "count": 8192, "at": [0, 0, 0]})); bad("spawn ghost 2", s2({"kind": "ghost", "count": 2, "at": [0, 0, 0]})); bad("spawn gazer 257", s2({"kind": "gazer", "count": 257, "at": [0, 0, 0]}))
    case("spawn gazer 256", s2({"kind": "gazer", "count": 256, "at": [0, 0, 0]})); bad("spawn titan 65", s2({"kind": "titan", "count": 65, "at": [0, 0, 0]})); bad("spawn gun 49", s2({"kind": "gun_rubber", "count": 49, "at": [0, 0, 0]}))
    bad("spawn behaviour", s2({"kind": "mule", "count": 1, "at": [0, 0, 0], "behaviour": "dance"})); bad("spawn higgs hold", s2({"kind": "higgs", "count": 1, "at": [0, 0, 0], "behaviour": "hold"}))
    bad("spawn gazer hold", s2({"kind": "gazer", "count": 1, "at": [0, 0, 0], "behaviour": "hold"})); bad("spawn mule toward", s2({"kind": "mule", "count": 1, "at": [0, 0, 0], "behaviour": "toward"}))
    case("spawn titan toward", s2({"kind": "titan", "count": 1, "at": [0, 0, 0], "behaviour": "toward"})); bad("spawn spread 501", s2({"kind": "mule", "count": 1, "at": [0, 0, 0], "spread": 501}))
    case("spawn spread 0", s2({"kind": "mule", "count": 1, "at": [0, 0, 0], "spread": 0})); case("spawn spread 500", s2({"kind": "mule", "count": 1, "at": [0, 0, 0], "spread": 500}))
    bad("spawn btarea spread 9", s2({"kind": "btarea", "count": 1, "at": [0, 0, 0], "spread": 9})); case("spawn btarea default", s2({"kind": "btarea", "count": 1, "at": [0, 0, 0]}))
    bad("spawn unknown field", s2({"kind": "mule", "count": 1, "at": [0, 0, 0], "speed": 5})); bad("spawn no at", s2({"kind": "mule", "count": 1}))
    bad("spawn options format 2", s2({"kind": "mule", "count": 1, "at": [0, 0, 0], "options": {"weather": "off"}}))
    bad("pvp friendly", put(minimal, ["pvp"], {"actions": [], "friendly_fire": True})); bad("pvp three", put(minimal, ["pvp"], {"actions": ["shove", "battery", "shove"]}))
    bad("pvp twice", put(minimal, ["pvp"], {"actions": ["shove", "shove"]})); bad("pvp unknown", put(minimal, ["pvp"], {"actions": ["punch"]})); bad("pvp no actions", put(minimal, ["pvp"], {}))
    case("pvp shoot", put(minimal, ["pvp"], {"actions": ["shoot"]})); case("pvp all", put(minimal, ["pvp"], {"actions": ["shoot", "battery", "shove"]})); bad("pvp four", put(minimal, ["pvp"], {"actions": ["shove", "battery", "shoot", "shoot"]}))
    base = {"id": "b1", "circle": {"at": [40, 0, 0], "radius": 12}, "side": 1}
    case("bases", put(minimal, ["areas"], [base, {"id": "b2", "polygon": [[0, 0], [9, 0], [9, 9]], "side": 2}])); bad("base side 5", put(minimal, ["areas"], [put(base, ["side"], 5)])); bad("base side 0", put(minimal, ["areas"], [put(base, ["side"], 0)])); bad("base zone", put(minimal, ["areas"], [put(base, ["capture"], True)]))
    case("pvp none", put(minimal, ["pvp"], {"actions": []})); case("pvp both", put(minimal, ["pvp"], {"actions": ["battery", "shove"]})); case("pvp null", put(minimal, ["pvp"], None))
    bad("not an object", "[]"); bad("not json", "{"); bad("not json word", "hello"); bad("empty", ""); bad("number", "5")
    bad("too long", json.dumps(put(minimal, ["text"], "t" * 280)) + " " * 66000)
    ob = lambda l, do: put(put(put(minimal, ["format"], 4), ["objects"], l), ["triggers"], [{"id": "t1", "when": {"after": 1}, "do": do}])
    camp = {"id": "camp", "asset": "soldier", "count": 4, "at": [1.13, 0, 3], "options": {"weather": "off"}, "name": "North gate", "group": "g1"}
    two = {"id": "o1", "asset": "mule", "count": 2, "at": [5, 0, 3], "behaviour": "hold", "spread": 3}
    old = {"spawn": {"kind": "mule", "count": 1, "at": [0, 0, 0]}}
    case("objects", ob([camp, two], [{"place": ["camp", "o1"]}])); case("object unplaced", ob([camp], [{"message": "m"}]))
    case("object placed team", ob([camp, two], [{"place": ["camp"], "where": "team"}, {"place": ["o1"]}, {"message": "m"}, {"place": ["camp"], "where": "one"}]))
    case("objects and old spawns", ob([camp, two], [old, {"place": ["camp"]}, old]))
    case("object placed twice after another", ob([camp], [{"place": ["camp"]}, {"place": ["camp"]}]))
    near = lambda m, do: put(ob([camp], do), ["triggers", 0, "when"], {"near": m})
    case("near 20", near(20, [{"place": ["camp"]}])); case("near 400", near(400, [{"message": "m"}, {"place": ["camp"]}])); bad("near 19", near(19, [{"place": ["camp"]}])); bad("near 401", near(401, [{"place": ["camp"]}]))
    bad("near nothing", near(100, [{"message": "m"}])); bad("near text", near("100", [{"place": ["camp"]}]))
    hut = {"id": "hut", "asset": "shelter", "at": [5.1, 0, 3], "yaw": 90, "name": "Dry spot"}
    case("structure", ob([hut, camp], [{"place": ["camp"]}])); case("structure plain", ob([drop(drop(hut, ["yaw"]), ["name"])], [{"message": "m"}])); bad("structure placed", ob([hut], [{"place": ["hut"]}]))
    bad("structure yaw 360", ob([put(hut, ["yaw"], 360)], [{"message": "m"}])); bad("structure count", ob([put(hut, ["count"], 2)], [{"message": "m"}])); bad("structure no at", ob([drop(hut, ["at"])], [{"message": "m"}]))
    ruin = {"id": "ruin", "asset": "scenery:ruin_buld_p005", "at": [5.1, 0, 3], "yaw": 45, "lift": -15, "tilt": 20, "name": "The bank", "group": "g1"}
    case("scenery", ob([ruin, put(put(ruin, ["id"], "tent"), ["asset"], "scenery:mnmd_tent_p017")], [{"message": "m"}])); case("scenery plain", ob([drop(drop(drop(ruin, ["lift"]), ["tilt"]), ["yaw"])], [{"message": "m"}])); case("scenery level", ob([put(put(ruin, ["lift"], 0), ["tilt"], 0)], [{"message": "m"}]))
    case("scenery shines", ob([put(ruin, ["shine"], "red"), put(put(ruin, ["id"], "tent"), ["shine"], "off"), put(put(ruin, ["id"], "hut"), ["shine"], "a-colour-to-come")], [{"message": "m"}]))
    def moving(how, do=[{"message": "m"}]): return ob([put(ruin, ["moves"], how), put(put(ruin, ["id"], "tent"), ["moves"], {"as": "mill", "seconds": 9}), put(ruin, ["id"], "still")], do)
    slide = {"as": "slide", "on": 80, "side": -5, "up": 2000, "turn": 90, "seconds": 5, "wait": 2, "after": 1}
    case("moves", moving(slide)); case("moves told", moving(slide, [{"move": ["ruin", "tent"], "where": "self"}])); case("moves told twice", moving(slide, [{"move": ["ruin"]}, {"move": ["ruin", "tent"]}]))
    for n, how in enumerate(({"as": "slide", "seconds": 1}, {"as": "slide", "on": 0, "turn": 0, "far": False, "seconds": 600}, {"as": "door", "seconds": 2}, {"as": "door", "turn": -110, "far": True, "seconds": 2}, {"as": "bridge", "turn": 90, "seconds": 9}, {"as": "round", "on": 200, "turn": -360, "seconds": 9, "wait": 5}, {"as": "wheel", "turn": 45, "seconds": 3})): case("moves %d" % n, moving(how))
    for n, how in enumerate(("slide", {"as": "slide"}, {"seconds": 3}, {"as": 3, "seconds": 3}, {"as": "spiral", "seconds": 3}, {"as": "toString", "seconds": 3}, {"as": "slide", "on": 2001, "seconds": 3}, {"as": "slide", "on": 1.5, "seconds": 3}, {"as": "slide", "seconds": 0}, {"as": "slide", "seconds": 601}, {"as": "slide", "far": True, "seconds": 3}, {"as": "door", "on": 5, "seconds": 3}, {"as": "door", "turn": 0, "seconds": 3}, {"as": "round", "on": -5, "seconds": 3}, {"as": "round", "side": 5, "seconds": 3}, {"as": "mill", "on": 5, "seconds": 3}, {"as": "slide", "seconds": 3, "told": True})): bad("moves bad %d" % n, moving(how))
    bad("moves of a shelter", ob([put(put(drop(drop(ruin, ["lift"]), ["tilt"]), ["asset"], "shelter"), ["moves"], slide)], [{"message": "m"}])); bad("moves nothing", moving(slide, [{"move": []}])); bad("moves text", moving(slide, [{"move": "ruin"}])); bad("moves twice", moving(slide, [{"move": ["ruin", "ruin"]}]))
    bad("moves still", moving(slide, [{"move": ["still"]}])); bad("moves nobody", moving(slide, [{"move": ["nobody"]}])); bad("moves and more", moving(slide, [{"move": ["ruin"], "message": "m"}])); bad("moves where", moving(slide, [{"move": ["ruin"], "where": "here"}]))
    way = {"as": "route", "path": "r1"}
    def routed(how, do=[{"message": "m"}], paths=None): return put(moving(how, do), ["paths"], [{"id": "r1", "points": line, "mode": "pingpong"}] if paths is None else paths)
    alone = dict(way, **{"with": 12}); escort = lambda doc, who="ruin": put(doc, ["stages", 0, "objectives"], [{"escort": who}])
    case("escort", escort(routed(alone))); case("escort all", escort(routed(dict(alone, pace=30, level=True, train=True, wait=0, after=0)))); case("only with somebody", routed(dict(way, **{"with": 60}))); bad("escort by itself", escort(routed(way))); bad("escort nobody", escort(routed(alone), "nobody")); bad("escort a mill", escort(routed(alone), "tent"))
    bad("escort text", escort(routed(alone), 5)); bad("escort and more", put(routed(alone), ["stages", 0, "objectives"], [{"escort": "ruin", "to": "finish"}]))
    for n, how in enumerate((dict(alone, wait=3), dict(alone, after=3), dict(way, **{"with": 3}), dict(way, **{"with": 61}), dict(way, **{"with": True}), {"as": "slide", "with": 12, "seconds": 3})): bad("escort bad %d" % n, routed(how))
    case("moves route", routed(way)); case("moves route all", routed(dict(way, pace=600, level=True, train=True, wait=600, after=9))); case("moves route told", routed(way, [{"move": ["ruin", "tent"]}])); bad("moves route nowhere", routed(way, paths=[]))
    for n, how in enumerate(({"as": "route"}, dict(way, path="r2"), dict(way, path=3), dict(way, pace=4), dict(way, pace=601), dict(way, level=1), dict(way, train="yes"), dict(way, seconds=4), dict(way, on=5), dict(way, turn=90), dict(way, far=True), dict(way, wait=601), dict(way, after=601),
                             {"as": "slide", "path": "r1", "seconds": 3}, {"as": "slide", "pace": 20, "seconds": 3}, {"as": "door", "level": True, "seconds": 3})): bad("moves route bad %d" % n, routed(how))
    lift = moving(slide, [{"move": ["ruin"]}]); case("called again", put(put(lift, ["triggers", 0, "once"], False), ["triggers", 0, "every"], 1)); bad("called again and more", put(put(moving(slide, [{"move": ["ruin"]}, {"message": "m"}]), ["triggers", 0, "once"], False), ["triggers", 0, "every"], 1))
    bad("shine in capitals", ob([put(ruin, ["shine"], "Red")], [{"message": "m"}])); bad("shine a number", ob([put(ruin, ["shine"], 3)], [{"message": "m"}])); bad("shine of a shelter", ob([put(put(drop(drop(ruin, ["lift"]), ["tilt"]), ["asset"], "shelter"), ["shine"], "red")], [{"message": "m"}]))
    figure = {**ruin, "asset": "scenery:figure_amelie"}; case("scenery size", ob([put(figure, ["size"], 900), put(put(figure, ["id"], "small"), ["size"], 5), put(put(figure, ["id"], "own"), ["size"], 100)], [{"message": "m"}])); case("scenery size only", ob([put(drop(drop(drop(figure, ["lift"]), ["tilt"]), ["yaw"]), ["size"], 250)], [{"message": "m"}]))
    bad("scenery size 4", ob([put(figure, ["size"], 4)], [{"message": "m"}])); bad("scenery size 3001", ob([put(figure, ["size"], 3001)], [{"message": "m"}])); bad("scenery size text", ob([put(figure, ["size"], "900")], [{"message": "m"}])); bad("size of a shelter", ob([put(put(drop(drop(ruin, ["lift"]), ["tilt"]), ["asset"], "shelter"), ["size"], 200)], [{"message": "m"}]))
    bad("scenery name", ob([put(ruin, ["asset"], "scenery:../x")], [{"message": "m"}])); bad("scenery lift", ob([put(ruin, ["lift"], 2001)], [{"message": "m"}])); bad("scenery tilt", ob([put(ruin, ["tilt"], 1.5)], [{"message": "m"}])); bad("scenery placed", ob([ruin], [{"place": ["ruin"]}])); bad("lift of a shelter", ob([put(put(ruin, ["asset"], "shelter"), ["lift"], 5)], [{"message": "m"}]))
    box = {"id": "box", "asset": "resins", "at": [5.1, 0, 3], "name": "Fragile", "group": "g2"}
    case("cargo", ob([box, hut, camp], [{"place": ["camp"]}])); case("cargo plain", ob([drop(drop(box, ["group"]), ["name"])], [{"message": "m"}])); bad("cargo placed", ob([box], [{"place": ["box"]}]))
    bad("cargo yaw", ob([put(box, ["yaw"], 90)], [{"message": "m"}])); bad("cargo no at", ob([drop(box, ["at"])], [{"message": "m"}]))
    arms = {"id": "arms", "asset": "rifle", "at": [5.1, 0, 3], "count": 3, "back": 30, "name": "For the brave", "group": "g2"}
    case("arms", ob([arms, box, put(put(arms, ["id"], "bags"), ["asset"], "blood_bag")], [{"message": "m"}])); case("arms plain", ob([{"id": "a", "asset": "grenades", "at": [1, 2, 3]}], [{"message": "m"}])); case("arms never", ob([put(arms, ["back"], 0)], [{"message": "m"}]))
    bad("arms 9", ob([put(arms, ["count"], 9)], [{"message": "m"}])); bad("arms back 5", ob([put(arms, ["back"], 5)], [{"message": "m"}])); bad("arms back 601", ob([put(arms, ["back"], 601)], [{"message": "m"}])); bad("cargo count", ob([put(box, ["count"], 2)], [{"message": "m"}]))
    bad("arms 61", ob([put(arms, ["id"], "r%d" % i) for i in range(61)], [{"message": "m"}])); bad("arms placed", ob([arms], [{"place": ["arms"]}])); bad("arms yaw", ob([put(arms, ["yaw"], 9)], [{"message": "m"}]))
    car = {"id": "car", "asset": "truck", "at": [5.1, 0, 3], "yaw": 45, "name": "Hauler"}
    case("vehicle", ob([car, box], [{"message": "m"}])); case("vehicle plain", ob([drop(drop(car, ["yaw"]), ["name"])], [{"message": "m"}])); bad("vehicle placed", ob([car], [{"place": ["car"]}])); bad("vehicle count", ob([put(car, ["count"], 1)], [{"message": "m"}]))
    case("vehicles 8", ob([put(car, ["id"], "v%d" % i) for i in range(8)], [{"message": "m"}])); bad("vehicles 9", ob([put(car, ["id"], "v%d" % i) for i in range(9)], [{"message": "m"}]))
    storm = {"id": "storm", "asset": "timefall", "at": [5.1, 0, 3], "radius": 150, "name": "Downpour"}
    case("weather", ob([storm, put(put(storm, ["id"], "sun"), ["asset"], "clear_sky")], [{"message": "m"}])); case("weather plain", ob([drop(storm, ["radius"])], [{"message": "m"}])); bad("weather placed", ob([storm], [{"place": ["storm"]}]))
    bad("weather 19 m", ob([put(storm, ["radius"], 19)], [{"message": "m"}])); bad("weather 7", ob([put(storm, ["id"], "v%d" % i) for i in range(7)], [{"message": "m"}])); bad("weather yaw", ob([put(storm, ["yaw"], 1)], [{"message": "m"}]))
    # Forces, machines and powers (format 5).
    pad = {"id": "pad", "asset": "launch_pad", "at": [5.1, 0, 3], "radius": 6, "strength": 300, "yaw": 90, "tilt": 60, "name": "Over the river"}
    case("force", ob([pad], [{"message": "m"}])); case("force plain", ob([drop(put(pad, ["asset"], name), ["radius"]) if name == "launch_pad" else {"id": name.replace("_", "-"), "asset": name, "at": [1, 2, 3]} for name in ("launch_pad", "low_gravity", "high_gravity", "well", "repulsor", "updraft", "slipstream", "cannon")], [{"message": "m"}]))
    bad("force tilt", ob([put(pad, ["tilt"], 86)], [{"message": "m"}])); bad("force yaw", ob([{"id": "w", "asset": "well", "at": [0, 0, 0], "yaw": 5}], [{"message": "m"}])); bad("force strength", ob([put(pad, ["strength"], 5)], [{"message": "m"}])); bad("force placed", ob([pad], [{"place": ["pad"]}]))
    door = {"id": "in", "asset": "portal", "at": [5.1, 0, 3], "yaw": 270, "to": "out"}; way = {"id": "out", "asset": "portal", "at": [900, 40, 3], "radius": 8, "strength": 250, "yaw": 90, "tilt": -45, "lift": 120, "name": "Up there"}
    case("portal", ob([door, way], [{"message": "m"}])); case("portal both", ob([door, put(way, ["to"], "in")], [{"message": "m"}])); case("portal shut", ob([drop(door, ["to"])], [{"message": "m"}])); bad("portal nowhere", ob([door], [{"message": "m"}])); bad("portal itself", ob([put(door, ["to"], "in")], [{"message": "m"}])); bad("portal to a pad", ob([put(door, ["to"], "pad"), pad], [{"message": "m"}]))
    for name, key, value in (("wide", "radius", 21), ("tilt", "tilt", 91), ("low", "lift", -1), ("high", "lift", 5001), ("quick", "strength", 501), ("two", "to", ["out"])): bad("portal " + name, ob([put(door, [key], value), way], [{"message": "m"}]))
    bad("pad to", ob([put(pad, ["to"], "out"), way], [{"message": "m"}])); bad("portal placed", ob([door, way], [{"place": ["in"]}]))
    bad("forces 65", ob([put(pad, ["id"], "p%d" % i) for i in range(65)], [{"message": "m"}]))
    case("machine", ob([put(car, ["machine"], {"jets": 40, "wings": True, "hover": True, "wheels": 35, "train": 12, "changes": True})], [{"message": "m"}])); case("machine plain", ob([put(car, ["machine"], {"jets": 0, "wheels": 10})], [{"message": "m"}])); bad("machine wheels", ob([put(car, ["machine"], {"wheels": 81})], [{"message": "m"}])); bad("machine train", ob([put(car, ["machine"], {"train": 21})], [{"message": "m"}])); bad("machine rocket", ob([put(car, ["machine"], {"rocket": 1})], [{"message": "m"}]))
    air = {"format": 5, "name": "Up", "start": {"at": [0, 0, 0]}, "checkpoints": [{"id": "c1", "at": [9, 0, 0], "gate": {"yaw": 90, "tilt": 20, "up": 120}}, {"id": "c2", "at": [30.5, 0, 0], "radius": 12, "name": "Over the ridge", "gate": {}}], "stages": [{"id": "s1", "objectives": [{"reach": ["c1", "c2"]}]}]}
    case("gate", air); bad("gate tilt", put(air, ["checkpoints", 0, "gate", "tilt"], 91)); bad("gate up", put(air, ["checkpoints", 0, "gate", "up"], 2001)); bad("gate yaw", put(air, ["checkpoints", 0, "gate", "yaw"], 360)); bad("gate roll", put(air, ["checkpoints", 0, "gate", "roll"], 1)); bad("gate true", put(air, ["checkpoints", 0, "gate"], True))
    case("tar", put(minimal, ["tar"], {"from": -10, "to": 300, "rise": 25, "wait": 0})); case("tar plain", put(minimal, ["tar"], {})); bad("tar to", put(minimal, ["tar"], {"from": 5, "to": 5})); bad("tar rise", put(minimal, ["tar"], {"rise": 601})); bad("tar deep", put(minimal, ["tar"], {"deep": 1}))
    beast = {"id": "beast", "asset": "whale", "count": 1, "at": [5, 0, 3], "options": {"lead": "ride"}}
    case("led", ob([beast], [{"place": ["beast"]}])); case("led boss", ob([put(put(beast, ["asset"], "titan"), ["options", "lead"], "boss")], [{"place": ["beast"]}])); case("led inline", ob([], [{"spawn": {"kind": "quad", "count": 1, "at": [0, 0, 0], "options": {"lead": "ride"}}}]))
    case("outlast", put(minimal, ["stages", 0, "objectives", 0], {"outlast": True})); bad("outlast false", put(minimal, ["stages", 0, "objectives", 0], {"outlast": False}))
    case("powers", put(minimal, ["powers"], {"leap": 120, "again": 2, "glide": True})); case("powers none", put(minimal, ["powers"], {"leap": 0, "again": 2})); case("powers giant", put(minimal, ["powers"], {"size": 60, "giant": 500})); case("powers size", put(minimal, ["powers"], {"size": 35, "leap": 40})); case("powers strand", put(minimal, ["powers"], {"strand": 120, "shove": 12})); case("powers pain", put(minimal, ["powers"], {"pain": 50})); case("powers tied and pain", put(minimal, ["powers"], {"tied": 15, "pain": 100})); bad("powers pain little", put(minimal, ["powers"], {"pain": 9})); bad("powers pain much", put(minimal, ["powers"], {"pain": 101})); case("powers tied", put(minimal, ["powers"], {"tied": 15})); case("powers tied and all", put(minimal, ["powers"], {"leap": 40, "size": 60, "giant": 500, "strand": 120, "shove": 12, "tied": 60})); bad("powers tied short", put(minimal, ["powers"], {"tied": 4})); bad("powers tied long", put(minimal, ["powers"], {"tied": 61})); case("powers shove", put(minimal, ["powers"], {"shove": 3})); bad("powers strand short", put(minimal, ["powers"], {"strand": 19})); bad("powers strand far", put(minimal, ["powers"], {"strand": 301})); bad("powers shove soft", put(minimal, ["powers"], {"shove": 2})); bad("powers shove hard", put(minimal, ["powers"], {"shove": 101})); bad("powers giant small", put(minimal, ["powers"], {"giant": 149})); bad("powers size small", put(minimal, ["powers"], {"size": 24})); bad("powers short", put(minimal, ["powers"], {"leap": 9})); bad("powers fly", put(minimal, ["powers"], {"fly": True}))
    bad("hour", put(minimal, ["hour"], 3)); case("storm", ob([put(storm, ["asset"], "storm")], [{"message": "m"}]))
    match = {"format": 4, "name": "Match", "start": {"at": [0, 0, 0]}, "areas": [{"id": "z1", "circle": {"at": [9, 0, 0], "radius": 20}, "capture": True}, {"id": "z2", "polygon": [[0, 0], [9, 0], [9, 9]], "capture": True}], "stages": [{"id": "s1", "objectives": [{"points": {"to": 100, "seconds": 600}}]}]}
    fight = put(put(put(match, ["areas"], []), ["pvp"], {"actions": ["shoot"]}), ["modes"], ["hostile"]); case("points shoot", fight); bad("points shove only", put(fight, ["pvp"], {"actions": ["shove"]}))
    case("points", match); case("points no end", put(match, ["stages", 0, "objectives", 0], {"points": {"to": 10}})); bad("points 9", put(match, ["stages", 0, "objectives", 0], {"points": {"to": 9}})); bad("points nothing", put(match, ["areas"], []))
    case("points teams", put(match, ["stages", 0, "objectives", 0], {"points": {"to": 50, "teams": 2}})); bad("points 1 team", put(match, ["stages", 0, "objectives", 0], {"points": {"to": 50, "teams": 1}})); case("points sides of the server", put(put(match, ["format"], 8), ["stages", 0, "objectives", 0], {"points": {"to": 50, "teams": 3, "factions": True}})); case("points sides not", put(match, ["stages", 0, "objectives", 0], {"points": {"to": 50, "teams": 3, "factions": False}})); bad("points sides two", put(match, ["stages", 0, "objectives", 0], {"points": {"to": 50, "teams": 2, "factions": True}})); bad("points sides word", put(match, ["stages", 0, "objectives", 0], {"points": {"to": 50, "teams": 3, "factions": "yes"}})); bad("points 5 teams", put(match, ["stages", 0, "objectives", 0], {"points": {"to": 50, "teams": 5}}))
    case("points back", put(match, ["stages", 0, "objectives", 0], {"points": {"to": 50, "back": 0}})); bad("points back 61", put(match, ["stages", 0, "objectives", 0], {"points": {"to": 50, "back": 61}}))
    raid = put(put(match, ["areas"], [{"id": f"b{n}", "circle": {"at": [n * 50, 0, 0], "radius": 9}, "side": n} for n in (1, 2)]), ["stages", 0, "objectives", 0], {"points": {"to": 100, "teams": 2, "crate": 50}}); points = ["stages", 0, "objectives", 0, "points"]
    case("crate", raid); case("crate none", put(put(match, ["stages", 0, "objectives", 0], {"points": {"to": 50, "teams": 2}}), points + ["crate"], 0)); bad("crate 9", put(raid, points + ["crate"], 9)); bad("crate 501", put(raid, points + ["crate"], 501)); bad("crate text", put(raid, points + ["crate"], "50"))
    hunt = put(put(put(match, ["areas"], []), ["modes"], ["race"]), ["stages", 0, "objectives", 0], {"points": {"to": 10000, "seconds": 300, "catch": "spread", "hide": True, "lead": 45}})
    case("catch", hunt); case("catch tag", put(put(hunt, points + ["hide"], False), points + ["catch"], "tag")); case("catch plain", put(hunt, ["stages", 0, "objectives", 0], {"points": {"to": 10, "seconds": 30, "catch": "tag"}})); case("catch hide plain", put(hunt, ["stages", 0, "objectives", 0], {"points": {"to": 10, "seconds": 30, "catch": "tag", "hide": True}}))
    for name, key, value in (("all", "catch", "all"), ("teams", "teams", 2), ("short", "seconds", 29), ("late", "lead", 121), ("word", "hide", "yes")): bad("catch " + name, put(hunt, points + [key], value))
    bad("catch together", put(hunt, ["modes"], ["race", "coop"])); case("catch hostile", put(hunt, ["modes"], ["hostile", "race"])); bad("hide alone", put(match, points + ["hide"], True)); bad("lead alone", put(match, points + ["lead"], 5))
    bad("crate alone", put(raid, points + ["teams"], 0)); bad("crate one base", put(raid, ["areas", 1, "side"], 1)); bad("crate three teams", put(raid, points + ["teams"], 3)); case("crate and zone", put(raid, ["areas"], raid["areas"] + match["areas"]))
    # People who stand in a job and talk (docs/design/people.md).
    ann = {"id": "p1", "asset": "person:prepper", "at": [3, 0, -4.5], "yaw": 270}; asks = put(ann, ["talk"], {"lines": ["You came.", "Will you take it?"], "answers": ["Now", "After dark"], "call": "Over here!"})
    def folk(person, when=None, first=None):
        doc = ob([person] if isinstance(person, dict) else person, [{"message": "m"}])
        if when is not None: doc["triggers"] = [{"id": "t1", "when": when, "do": [{"message": "m"}]}]
        if first is not None: doc["stages"][0]["objectives"].insert(0, first)
        return doc
    case("person", folk(ann)); case("person talks", folk(asks)); case("person all", folk({**asks, "pose": "sit", "looks": False, "lift": -15, "name": "Ann", "group": "camp"})); case("person light", folk({**asks, "looks": False, "shine": "warm"})); bad("person light number", folk({**ann, "shine": 3})); case("person stand", folk(put(ann, ["pose"], "stand"))); case("person call only", folk(put(ann, ["talk"], {"call": "Hey!"}))); case("person empty talk", folk(put(ann, ["talk"], {})))
    case("person when", folk(asks, {"talk": "p1"})); case("person answer", folk(asks, {"talk": "p1", "answer": 2})); case("person goal", folk(asks, None, {"talk": "p1"})); case("person several", folk([asks, {**ann, "id": "p2", "asset": "person:fragile", "pose": "wave"}], {"talk": "p1", "answer": 1}, {"talk": "p1"}))
    bad("person nobody", folk(put(ann, ["asset"], "person:nobody"))); bad("person empty", folk(put(ann, ["asset"], "person:"))); bad("person sam", folk(put(ann, ["asset"], "person:sam"))); bad("person no place", folk(drop(ann, ["at"]))); bad("person yaw", folk(put(ann, ["yaw"], 360))); bad("person lift", folk(put(ann, ["lift"], 2001))); bad("person count", folk(put(ann, ["count"], 2)))
    bad("person pose", folk(put(ann, ["pose"], "fly"))); bad("person looks", folk(put(ann, ["looks"], 1))); bad("person lines 9", folk(put(ann, ["talk"], {"lines": ["a"] * 9}))); bad("person line long", folk(put(ann, ["talk"], {"lines": ["a" * 241]}))); case("person line full", folk(put(ann, ["talk"], {"lines": ["a" * 240] * 8, "answers": ["b" * 48] * 3, "call": "c" * 60})))
    bad("person answers 4", folk(put(asks, ["talk", "answers"], ["a"] * 4))); bad("person answer long", folk(put(asks, ["talk", "answers"], ["a" * 49]))); bad("person answers alone", folk(put(ann, ["talk"], {"answers": ["Yes"]}))); bad("person call long", folk(put(asks, ["talk", "call"], "c" * 61))); bad("person talk field", folk(put(asks, ["talk", "voice"], 1))); bad("person line empty", folk(put(ann, ["talk"], {"lines": [""]}))); bad("person talk text", folk(put(ann, ["talk"], "Hello")))
    bad("person when nobody", folk(asks, {"talk": "p2"})); bad("person when silent", folk(ann, {"talk": "p1"})); bad("person when answer 3", folk(asks, {"talk": "p1", "answer": 3})); bad("person when answer 0", folk(asks, {"talk": "p1", "answer": 0})); bad("person when field", folk(asks, {"talk": "p1", "at": 1})); bad("person goal nobody", folk(asks, None, {"talk": "p9"})); bad("person goal silent", folk(ann, None, {"talk": "p1"})); bad("person goal answer", folk(asks, None, {"talk": "p1", "answer": 1}))
    many = [{**ann, "id": f"p{n}"} for n in range(41)]; case("people 40", folk(many[:40])); bad("people 41", folk(many)); bad("person placed", ob([ann], [{"place": ["p1"]}]))
    both = folk(asks, {"talk": "p1"}); both["triggers"][0]["also"] = [{"time": 5}]; case("person also", both); swapped = folk(asks, {"time": 5}); swapped["triggers"][0]["also"] = [{"talk": "p1", "answer": 1}]; case("person in also", swapped)
    # People who walk, and where they have to get (docs/design/people.md).
    def walk(person, first=None, when=None, mode="once", finish=True):
        doc = folk(person, when, first); doc["paths"] = [{"id": "r1", "points": line, "mode": mode}]; doc["checkpoints"] = [{"id": "c1", "at": [3, 0, 40], "radius": 10}]
        if finish: doc["finish"] = {"at": [900, 0, 900]}
        return doc
    about = put(ann, ["walks"], {"as": "about"}); along = put(asks, ["walks"], {"as": "along", "answer": 1}); route = put(asks, ["walks"], {"as": "route", "path": "r1", "pace": "run", "wait": 5, "told": True, "answer": 2})
    case("walks about", walk(about)); case("walks about within", walk(put(ann, ["walks"], {"as": "about", "within": 20, "pace": "hurry"}))); case("walks along", walk(along)); case("walks route", walk(route)); case("walks route plain", walk(put(ann, ["walks"], {"as": "route", "path": "r1", "pace": "walk", "wait": 0, "told": False}))); case("walks about told", walk(put(asks, ["walks"], {"as": "about", "told": True}))); case("walks guide", walk(put(route, ["walks", "guides"], True))); case("walks no guide", walk(put(route, ["walks", "guides"], False)))
    case("bring finish", walk(along, {"bring": "p1", "to": "finish"})); case("bring", walk(along, {"bring": "p1"})); case("bring checkpoint", walk(along, {"bring": "p1", "to": "c1"})); case("arrived", walk(route, None, {"arrived": "p1"})); case("arrived brought", walk(along, {"bring": "p1", "to": "c1"}, {"arrived": "p1"}))
    case("bring about near", walk(put(ann, ["walks"], {"as": "about", "within": 60}), {"bring": "p1", "to": "c1"})); bad("bring about far", walk(put(ann, ["walks"], {"as": "about", "within": 8}), {"bring": "p1", "to": "c1"})); bad("bring route elsewhere", walk(route, {"bring": "p1", "to": "finish"}))
    for name, key, value in (("fly", "as", "fly"), ("as number", "as", 1), ("within 1", "within", 1), ("within 61", "within", 61), ("path", "path", "r1"), ("wait", "wait", 3), ("pace", "pace", "crawl"), ("answer", "answer", 1), ("field", "speed", 2)): bad("walks " + name, walk(put(about, ["walks", key], value)))
    for name, key, value in (("path none", "path", "r9"), ("wait 601", "wait", 601), ("answer 3", "answer", 3), ("told text", "told", "yes"), ("within", "within", 9)): bad("walks route " + name, walk(put(route, ["walks", key], value)))
    bad("walks guide untold", walk(put(ann, ["walks"], {"as": "route", "path": "r1", "guides": True}))); bad("walks guide about", walk(put(asks, ["walks"], {"as": "about", "told": True, "guides": True}))); bad("walks guide text", walk(put(route, ["walks", "guides"], "yes"))); bad("walks route no path", walk(drop(route, ["walks", "path"]))); bad("walks along pace", walk(put(along, ["walks", "pace"], "run"))); bad("walks along told", walk(put(along, ["walks", "told"], True))); bad("walks along silent", walk(put(ann, ["walks"], {"as": "along"}))); bad("walks told silent", walk(put(ann, ["walks"], {"as": "about", "told": True}))); bad("walks text", walk(put(ann, ["walks"], "about"))); bad("walks empty", walk(put(ann, ["walks"], {})))
    bad("bring nobody", walk(along, {"bring": "p9"})); bad("bring who stays", walk(asks, {"bring": "p1"})); bad("bring no finish", walk(along, {"bring": "p1"}, None, "once", False)); bad("bring nowhere", walk(along, {"bring": "p1", "to": "c9"})); bad("bring field", walk(along, {"bring": "p1", "at": 1})); bad("arrived nobody", walk(along, None, {"arrived": "p9"})); bad("arrived never", walk(along, None, {"arrived": "p1"})); bad("arrived round", walk(route, None, {"arrived": "p1"}, "loop")); bad("arrived about", walk(about, None, {"arrived": "p1"}))
    twice = walk(along, {"bring": "p1", "to": "c1"}); twice["stages"].append({"id": "s9", "objectives": [{"bring": "p1", "to": "finish"}]}); bad("bring two places", twice)
    # Cameras (docs/design/film.md).
    cam = {"id": "k1", "asset": "camera", "at": [5, 31.5, -5]}; full_cam = {**cam, "yaw": 120, "tilt": -14, "seconds": 7, "move": "round", "lens": "long", "text": "The camp.", "name": "High", "group": "camp"}
    case("camera", ob([cam], [{"message": "m"}])); case("camera all", ob([full_cam], [{"show": ["k1"]}])); case("camera plain", ob([{**cam, "move": "nearer", "lens": "normal", "seconds": 5, "tilt": 0, "text": ""}], [{"show": ["k1"], "where": "team"}]))
    case("cameras", ob([cam, {**full_cam, "id": "k2"}, {**cam, "id": "k3"}], [{"show": ["k2", "k1"]}, {"message": "m"}, {"show": ["k1"]}])); case("cameras 40", ob([{**cam, "id": f"k{n}"} for n in range(40)], [{"message": "m"}])); bad("cameras 41", ob([{**cam, "id": f"k{n}"} for n in range(41)], [{"message": "m"}]))
    for name, key, value in (("tilt", "tilt", 90), ("tilt low", "tilt", -90), ("seconds", "seconds", 1), ("seconds long", "seconds", 21), ("move", "move", "loop"), ("lens", "lens", "fish"), ("text long", "text", "a" * 161), ("yaw", "yaw", 360), ("count", "count", 2), ("lift", "lift", 3)): bad("camera " + name, ob([put(full_cam, [key], value)], [{"message": "m"}]))
    bad("camera no place", ob([drop(cam, ["at"])], [{"message": "m"}])); bad("camera placed", ob([cam], [{"place": ["k1"]}])); bad("show nothing", ob([cam], [{"show": []}])); bad("show unknown", ob([cam], [{"show": ["k9"]}])); bad("show twice", ob([cam], [{"show": ["k1", "k1"]}])); bad("show a camp", ob([camp], [{"show": ["camp"]}])); bad("show text", ob([cam], [{"show": "k1"}])); bad("show and more", ob([cam], [{"show": ["k1"], "message": "m"}]))
    # Back at the last checkpoint: after a fall, or where something sends them (mod/returns.h).
    case("calm", put(minimal, ["calm"], True)); case("calm said no", put(minimal, ["calm"], False)); case("calm and falls", put(put(minimal, ["calm"], True), ["falls"], 5)); bad("calm 1", put(minimal, ["calm"], 1)); bad("calm text", put(minimal, ["calm"], "yes"))
    other_job = "0123456789ab"; case("for one side", put(minimal, ["faction"], "mules")); case("after another", put(minimal, ["after"], other_job)); case("quest line", put(put(put(minimal, ["after"], other_job), ["faction"], "drowned"), ["calm"], True))
    for value in ("pirates", "", 1, None, ["mules"]): bad(f"side {value}", put(minimal, ["faction"], value))
    for value in ("", "0123456789a", "0123456789AB", "0123456789il", 7, True): bad(f"after {value}", put(minimal, ["after"], value))
    case("falls", put(minimal, ["falls"], 5)); case("falls none", put(minimal, ["falls"], 0)); case("falls and tar", put(put(minimal, ["falls"], 50), ["tar"], {})); bad("falls 2", put(minimal, ["falls"], 2)); bad("falls 51", put(minimal, ["falls"], 51)); bad("falls text", put(minimal, ["falls"], "5"))
    send = ob([], [{"back": True}]); case("back", send); case("back often", put(put(send, ["triggers", 0, "once"], False), ["triggers", 0, "every"], 1)); bad("back false", ob([], [{"back": False}])); bad("back and often", put(put(ob([], [{"back": True}, {"message": "m"}]), ["triggers", 0, "once"], False), ["triggers", 0, "every"], 1))
    # Signs (docs/design/signs.md).
    sign = {"id": "w1", "asset": "sign", "at": [4, 0.25, 7], "text": "Down here|and mind the tar"}
    case("sign", ob([sign], [{"message": "m"}])); case("sign all", ob([{**sign, "lift": 0, "size": 30, "tint": "red", "look": "board", "yaw": 90, "name": "Gate", "group": "g1"}], [{"message": "m"}])); case("sign own numbers", ob([{**sign, "lift": 25, "size": 5, "tint": "blue", "look": "light"}], [{"message": "m"}]))
    case("sign north", ob([{**sign, "yaw": 0}], [{"message": "m"}])); case("sign arrow", ob([{**sign, "look": "arrow"}], [{"message": "m"}])); case("sign arrow turned", ob([{**sign, "look": "arrow", "yaw": 270, "size": 100, "lift": 2000}], [{"message": "m"}])); case("sign bars", ob([{**sign, "text": "|a||b|c d|e"}], [{"message": "m"}])); case("sign other letters", ob([{**sign, "text": "Ждите здесь|\u5f85\u3063\u3066"}], [{"message": "m"}]))
    for n, tint in enumerate(("blue", "white", "gold", "green", "red", "violet")): case("sign " + tint, ob([{**sign, "tint": tint}, {**sign, "id": "w2", "tint": tint, "size": n + 1}], [{"message": "m"}]))
    for name, key, value in (("empty", "text", ""), ("bars only", "text", "| |"), ("long", "text", "a" * 81), ("space", "text", " a"), ("text number", "text", 5), ("tint", "tint", "pink"), ("tint any", "tint", "any"), ("look", "look", "neon"), ("size 0", "size", 0), ("size 101", "size", 101), ("lift low", "lift", -1), ("lift high", "lift", 2001), ("yaw", "yaw", 360), ("tilt", "tilt", 5), ("kind", "asset", "sign:big")): bad("sign " + name, ob([put(sign, [key], value)], [{"message": "m"}]))
    case("sign longest", ob([put(sign, ["text"], "a" * 80)], [{"message": "m"}])); bad("sign no text", ob([drop(sign, ["text"])], [{"message": "m"}])); bad("sign no place", ob([drop(sign, ["at"])], [{"message": "m"}])); bad("sign placed", ob([sign], [{"place": ["w1"]}])); case("signs 100", ob([{**sign, "id": f"w{n}"} for n in range(100)], [{"message": "m"}])); bad("signs 101", ob([{**sign, "id": f"w{n}"} for n in range(101)], [{"message": "m"}]))
    # Things to pick up (docs/design/picks.md).
    gem = {"id": "x1", "asset": "pick:crystal", "at": [4, 0.25, 7]}; boots = {"id": "x2", "asset": "pick:leap", "at": [9, 0, 7]}; reds = [{**gem, "tint": "red"}, {**gem, "id": "x3", "tint": "red"}, {**gem, "id": "x4"}]
    def lies(things, when=None, goal=None):
        doc = ob(things, [{"message": "m"}])
        if when is not None: doc["triggers"] = [{"id": "t1", "when": when, "do": [{"message": "m"}]}]
        if goal is not None: doc["stages"][0]["objectives"].append(goal)
        return doc
    case("pick", lies([gem])); case("pick all", lies([{**gem, "lift": 0, "back": 20, "worth": 25, "tint": "violet", "name": "High", "group": "g1"}])); case("pick own numbers", lies([{**gem, "lift": 11, "back": 0, "worth": 5, "tint": "gold"}, {**boots, "back": 20, "lift": 11, "first": False}]))
    for n, kind in enumerate(("leap", "speed", "shield", "blood", "giant", "surprise")): case("pick " + kind, lies([{**boots, "asset": "pick:" + kind}, {**boots, "id": "x9", "asset": "pick:" + kind, "back": 0, "first": True, "lift": 2000}]))
    for name, key, value in (("tint", "tint", "pink"), ("tint any", "tint", "any"), ("worth 0", "worth", 0), ("worth 101", "worth", 101), ("back 4", "back", 4), ("back 601", "back", 601), ("lift low", "lift", -1), ("lift high", "lift", 2001), ("first", "first", True), ("yaw", "yaw", 3), ("count", "count", 2)): bad("pick " + name, lies([put(gem, [key], value)]))
    for name, key, value in (("worth", "worth", 5), ("tint", "tint", "gold"), ("first text", "first", 1), ("kind", "asset", "pick:wings"), ("no kind", "asset", "pick:")): bad("pick leap " + name, lies([put(boots, [key], value)]))
    bad("pick no place", lies([drop(gem, ["at"])])); bad("pick placed", ob([gem], [{"place": ["x1"]}])); case("picks 300", lies([{**gem, "id": f"x{n}"} for n in range(300)])); bad("picks 301", lies([{**gem, "id": f"x{n}"} for n in range(301)]))
    case("pick when", lies([boots], {"picked": "x2"})); case("pick when crystal", lies([gem], {"picked": "x1"})); bad("pick when nobody", lies([boots], {"picked": "x9"})); bad("pick when a camp", lies([camp, boots], {"picked": "camp"})); bad("pick when field", lies([boots], {"picked": "x2", "count": 1}))
    case("crystals", lies(reds, {"crystals": "red"})); case("crystals some", lies(reds, {"crystals": "any", "count": 3})); case("crystals one", lies(reds, {"crystals": "red", "count": 1})); bad("crystals none", lies(reds, {"crystals": "blue"})); bad("crystals colour", lies(reds, {"crystals": "pink"})); bad("crystals too many", lies(reds, {"crystals": "red", "count": 3})); case("crystals back", lies([{**reds[0], "back": 9}] + reds[1:], {"crystals": "red", "count": 40}))
    bad("crystals of others", lies([boots], {"crystals": "any"})); bad("crystals text", lies(reds, {"crystals": "red", "count": "2"})); bad("crystals field", lies(reds, {"crystals": "red", "of": 2}))
    case("collect", lies(reds, None, {"collect": "any"})); case("collect some", lies(reds, None, {"collect": "red", "count": 2})); bad("collect too many", lies(reds, None, {"collect": "any", "count": 4})); bad("collect none", lies([boots], None, {"collect": "any"})); bad("collect colour", lies(reds, None, {"collect": "pink"})); bad("collect field", lies(reds, None, {"collect": "any", "by": "all"})); bad("collect true", lies(reds, None, {"collect": True}))
    both = lies(reds, {"crystals": "red"}); both["triggers"][0]["also"] = [{"picked": "x4"}, {"after": 5}]; case("picks also", both); case("points for crystals", put(put(match, ["areas"], []), ["objects"], [gem])); bad("points for boots", put(put(match, ["areas"], []), ["objects"], [boots])); case("pick swift", put(lies([boots]), ["modes"], ["race"]))
    bad("points field", put(match, ["stages", 0, "objectives", 0], {"points": {"to": 10, "color": 1}})); case("capture false", put(match, ["areas", 1, "capture"], False)); bad("capture text", put(match, ["areas", 0, "capture"], "yes"))
    bad("place unknown", ob([camp], [{"place": ["nobody"]}])); bad("place twice", ob([camp], [{"place": ["camp", "camp"]}])); bad("place none", ob([camp], [{"place": []}]))
    bad("place text", ob([camp], [{"place": "camp"}])); bad("place where", ob([camp], [{"place": ["camp"], "where": "here"}])); bad("place and more", ob([camp], [{"place": ["camp"], "message": "m"}]))
    bad("object twice", ob([camp, camp], [{"message": "m"}])); bad("object reserved", ob([put(camp, ["id"], "start")], [{"message": "m"}])); bad("object no id", ob([drop(camp, ["id"])], [{"message": "m"}]))
    bad("object asset", ob([put(camp, ["asset"], "dragon")], [{"message": "m"}])); bad("object no asset", ob([drop(camp, ["asset"])], [{"message": "m"}])); bad("object count", ob([put(two, ["count"], 0)], [{"message": "m"}]))
    bad("object field", ob([put(camp, ["speed"], 3)], [{"message": "m"}])); bad("object group", ob([put(camp, ["group"], "A b")], [{"message": "m"}])); bad("object name", ob([put(camp, ["name"], "n" * 49)], [{"message": "m"}]))
    bad("object id of a checkpoint", ob([put(camp, ["id"], "c1")], [{"message": "m"}])); bad("objects not a list", put(minimal, ["objects"], {}))
    case("ids across lists", {"format": 1, "name": "Ids", "start": {"at": [0, 0, 0]}, "checkpoints": [{"id": "a-1_x", "at": [0, 0, 0]}], "areas": [{"id": "a2", "circle": {"at": [0, 0, 0], "radius": 5}}],
                              "stages": [{"id": "s1", "objectives": [{"reach": ["a-1_x"]}]}]})
    bad("id across lists", {"format": 1, "name": "Ids", "start": {"at": [0, 0, 0]}, "checkpoints": [{"id": "x1", "at": [0, 0, 0]}], "areas": [{"id": "x1", "circle": {"at": [0, 0, 0], "radius": 5}}],
                            "stages": [{"id": "s1", "objectives": [{"reach": ["x1"]}]}]})
    bad("trigger id as stage", {"format": 1, "name": "Ids", "start": {"at": [0, 0, 0]}, "stages": [{"id": "s1", "objectives": [{"survive": {"seconds": 3}}]}],
                                "triggers": [{"id": "s1", "when": {"after": 1}, "do": [{"message": "m"}]}]})
    case("trigger refers forward", {"format": 1, "name": "Fwd", "start": {"at": [0, 0, 0]}, "stages": [{"id": "s1", "objectives": [{"defeat": "t2"}]}],
                                    "triggers": [{"id": "t1", "when": {"stage": "s1", "at": "end"}, "do": [{"stage": "s1"}]},
                                                 {"id": "t2", "when": {"after": 1}, "do": [{"boss_trap": {"boss": "quad", "at": [1, 2, 3]}}]}]})
    # Strings made from the vectors above, then damaged: the editor must read what the C++ code writes and refuse what it refuses.
    second = run(tool, {"docs": [d["doc"] for d in docs], "routes": [], "pastes": [], "decodes": []})
    pastes = []
    for d, r in zip(docs, second["docs"]):
        if r["ok"]:
            p = r["paste"]
            pastes.append({"name": "paste of " + d["name"], "text": p})
    first_paste = pastes[0]["text"]
    for name, text in [("lower case", first_paste.lower()), ("spaced", " " + first_paste[:20] + "\n" + first_paste[20:] + " "), ("no dashes", first_paste.replace("-", "")),
                       ("truncated", first_paste[:-5]), ("crc byte", first_paste[:6] + ("1" if first_paste[6] != "1" else "2") + first_paste[7:]), ("prefix", "DSJ2" + first_paste[4:]),
                       ("junk", "DSJ1-@@@@@"), ("short", "DSJ1-0"), ("empty", ""), ("route string", dsr[1]), ("appended", first_paste + "0000"), ("O for zero", first_paste.replace("0", "O")),
                       ("I L for one", first_paste.replace("1", "I", 1))]:
        pastes.append({"name": "paste " + name, "text": text})
    third = run(tool, {"docs": [], "routes": [], "pastes": [p["text"] for p in pastes], "decodes": dsr + [first_paste, "", "DSR1-", dsr[0][:-3], dsr[0].lower(), " " + dsr[0] + " "]})
    out = {"docs": [dict(d, **r) for d, r in zip(docs, second["docs"])], "routes": [{"input": p, **r} for p, r in zip(routes, first["routes"])],
           "pastes": [dict(p, **r) for p, r in zip(pastes, third["pastes"])], "decodes": third["decodes"], "decode_inputs": dsr + [first_paste, "", "DSR1-", dsr[0][:-3], dsr[0].lower(), " " + dsr[0] + " "],
           "limits": third["limits"], "spawn_kinds": third["spawn_kinds"], "rules": third["rules"], "bosses": third["bosses"]}
    with open(out_path, "w") as f:
        json.dump(out, f, separators=(",", ":"))
    print("job vectors: %d documents (%d valid), %d routes, %d strings" % (len(docs), sum(1 for r in second["docs"] if r["ok"]), len(routes), len(pastes)))


main(sys.argv[1], sys.argv[2])
