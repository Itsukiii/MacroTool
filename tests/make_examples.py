from storage import library, preferences, run_defaults, Document, Library
from pathlib import Path

def example():
    d = library()
    d["library_id"] = "pulse-demo-01"
    for i,(name,ms) in enumerate(zip(["点击输入框","输入数字","确认"],[100,200,300])):
        key = (dict(button="left", x=500, y=420),dict(vk=49,scan=2,extended=False),
               dict(vk=13,scan=28,extended=False))[i]
        prefix = "key_" if i else ""
        rows = [dict(key,type=prefix+"down"),dict(type="wait",duration_us=ms*1000),dict(key,type=prefix+"up")]
        d["events"].append(dict(id=101+i, name=name, actions=rows,run=run_defaults()))
    steps = [dict(type="event",event_id=i) if i else dict(type="pause",duration_ms=1000)
             for i in [101,0,101,0,102,103]]
    d["chains"].append(dict(id=1,name="填写表单",steps=steps,run=run_defaults()))
    d.update(next_chain_id=2,next_event_id=104)
    return d


if __name__ == "__main__":
    root = Path(__file__).resolve().parents[1]/"examples"
    data = example()
    p = preferences()
    p["ui"].update(library_id=data["library_id"],events=101,chains=1,page="events")
    lib=Library(root/"config/library.json")
    lib.load()
    lib.save(data)
    prefs=Document(root/"settings.json",True)
    prefs.load()
    prefs.save(p)

