import re

with open("p2p_transport_channel_unittest.cc", "r") as f:
    text = f.read()

# Pattern 1: CreateEnvironment(time_controller_.GetClock(), time_controller_.GetTaskQueueFactory(), CreateTestFieldTrialsPtr( ... ))
# Can span lines.
pattern1 = re.compile(
    r"env_ = CreateEnvironment\(\s*time_controller_\.GetClock\(\),\s*time_controller_\.GetTaskQueueFactory\(\),\s*CreateTestFieldTrialsPtr\((.*?)\)\);",
    re.DOTALL
)

def repl1(m):
    trials = m.group(1).strip()
    return f"env_ = CreateTestEnvironment({{{{\n      .field_trials = CreateTestFieldTrialsPtr({trials}),\n      .time = &time_controller_}}}});"

text = pattern1.sub(repl1, text)

# Pattern 2: const Environment env_ = CreateEnvironment();
text = text.replace("const Environment env_ = CreateEnvironment();", "const Environment env_ = CreateTestEnvironment();")

# Pattern 3: CreateEnvironment(time_controller_.GetClock()) -> CreateTestEnvironment({.time = time_controller_.GetClock()})
pattern3 = re.compile(r"CreateEnvironment\(time_controller_\.GetClock\(\)\)")
text = pattern3.sub(r"CreateTestEnvironment({.time = time_controller_.GetClock()})", text)

with open("p2p_transport_channel_unittest.cc", "w") as f:
    f.write(text)
