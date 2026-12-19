GROUPS = ("Lights", "Switches", "Sensors")

def section(key):
    return 0 if key.startswith("light.") else 1 if key.startswith("switch.") else 2

def groups(keys):
    return [[i for i,key in enumerate(keys) if section(key)==g] for g in range(3)]
