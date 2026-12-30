-- Offline behavioral test of the shipped selector. No PipeWire, phone or headset.
local hooks, managers, headset_profiles = {}, {}, {}
local speaker = false
local noop = function () end
local function iter (items)
  local i = 0
  return function () i = i + 1; return items [i] end
end

package.preload ["common-utils"] = function ()
  return { parseParam = function (p) return p end }
end
package.preload ["device-info-cache"] = function () return {} end
Log = { open_topic = function () return { info = noop } end }
Settings = { get_boolean = function () return speaker end, subscribe = noop }
Plugin = { find = function () return { connect = noop } end }
Constraint = function (t) return t end
Interest = function (t) return t end
EventInterest = function (t) return t end
ObjectManager = function (t)
  local api = t [1] [1] [3]
  local om = {
    activated = false,
    activate = function (self) self.activated = true end,
    iterate = function (self)
      if self.activated and api == "bluez5" then
        return iter ({ { iterate_params = function (_, kind)
          assert (kind == "Profile")
          return iter (headset_profiles)
        end } })
      end
      return iter ({})
    end
  }
  managers [api] = om
  return om
end
SimpleEventHook = function (t)
  return { register = function () hooks [t.name] = t.execute end }
end

dofile (assert (arg [1]))
assert (managers.bluez5.activated, "BlueZ manager must be activated")
local select_profile = assert (hooks ["marathon/find-call-profile"])
local function select (card, profiles, opts)
  local p = {
    ["api.alsa.card.name"] = card,
    ["marathon.call.profile"] = opts.named,
    ["marathon.call.speaker-profile"] = opts.speaker_named,
  }
  local dev = { properties = p, iterate_params = function (_, kind)
    assert (kind == "EnumProfile")
    return iter (profiles)
  end }
  local data = { ["selected-profile"] = opts.selected }
  local ev = {
    get_subject = function () return dev end,
    get_data = function (_, k) return data [k] end,
    set_data = function (_, k, v) data [k] = v end
  }
  speaker = opts.speaker or false
  routed = not opts.not_routed
  headset_profiles = opts.headset or {}
  select_profile (ev)
  local chosen = data ["selected-profile"]
  return chosen and chosen.name
end
local profiles = {
  { name = "Voice Call Earpiece", priority = 100, available = "yes" },
  { name = "Voice Call Speaker", priority = 90, available = "yes" },
  { name = "Voice Call BT", priority = 400, available = "yes" }
}
local hfp = { { name = "headset-head-unit-cvsd" } }
assert (select ("p26-mt6366", profiles, { not_routed = true }) == nil)
assert (select ("p26-mt6366", profiles, {}) == "Voice Call Earpiece")
assert (select ("p26-mt6366", profiles, { speaker = true }) == "Voice Call Speaker")
assert (select ("p26-mt6366", profiles, { headset = { { name = "a2dp-sink" } } }) == "Voice Call Earpiece")
assert (select ("p26-mt6366", profiles, { headset = hfp }) == "Voice Call BT")
assert (select ("p26-mt6366", profiles, { headset = hfp, named = "Voice Call Earpiece" }) == "Voice Call BT")
assert (select ("q25-mt6366", profiles, { headset = hfp, named = "Voice Call Earpiece" }) == "Voice Call Earpiece")
assert (select ("q25-mt6366", profiles, { headset = hfp, speaker = true }) == "Voice Call Speaker")
profiles [3].available = "no"
assert (select ("p26-mt6366", profiles, { headset = hfp, named = "Voice Call Earpiece" }) == "Voice Call Earpiece")
assert (select ("p26-mt6366", profiles, { headset = hfp, speaker = true }) == "Voice Call Speaker")
assert (select ("p26-mt6366", profiles, { headset = hfp, selected = { name = "Earlier" } }) == "Earlier")
print ("11 SCO profile selection assertions passed")
