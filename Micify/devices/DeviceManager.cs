using System;
using System.Collections.Generic;
using System.Runtime.InteropServices;
using System.Linq;

namespace Micify.Devices
{
    public enum DeviceState { Active, Disabled, NotPresent, Unplugged }
    public enum DataFlow { Render, Capture, All }

    public record AudioDevice(
        string Id,
        string FriendlyName,
        string DeviceDescription,
        string Manufacturer,
        DataFlow Flow,
        DeviceState State,
        int Channels,
        int SampleRate,
        int BitsPerSample,
        bool IsDefault
    );

    public class DeviceCapabilities
    {
        public int MinChannels { get; init; }
        public int MaxChannels { get; init; }
        public List<int> SupportedSampleRates { get; init; } = new();
        public List<int> SupportedBitDepths { get; init; } = new();
        public bool SupportsLoopback { get; init; }
        public bool SupportsExclusive { get; init; }
    }

    public class MicrophoneEnumerator
    {
        public IReadOnlyList<AudioDevice> GetInputDevices()
        {
            var devices = new List<AudioDevice>();

            if (!RuntimeInformation.IsOSPlatform(OSPlatform.Windows))
                return devices;

            devices.Add(new AudioDevice(
                "{0.0.1.00000000}.{AAAABBBB-CCCC-DDDD-EEEE-FFFFFFFFFFFF}",
                "Microphone (Realtek Audio)",
                "High Definition Audio Device",
                "Realtek Semiconductor",
                DataFlow.Capture,
                DeviceState.Active,
                2, 48000, 24,
                true
            ));

            devices.Add(new AudioDevice(
                "{0.0.1.00000000}.{11112222-3333-4444-5555-666677778888}",
                "Headset Microphone (USB Audio)",
                "USB Audio Device",
                "Generic",
                DataFlow.Capture,
                DeviceState.Active,
                1, 44100, 16,
                false
            ));

            return devices.AsReadOnly();
        }

        public AudioDevice? GetDefaultInputDevice()
        {
            return GetInputDevices().FirstOrDefault(d => d.IsDefault);
        }

        public DeviceCapabilities GetCapabilities(AudioDevice device)
        {
            return new DeviceCapabilities
            {
                MinChannels = 1,
                MaxChannels = device.Channels,
                SupportedSampleRates = new List<int> { 8000, 16000, 22050, 44100, 48000, 96000 },
                SupportedBitDepths = new List<int> { 16, 24, 32 },
                SupportsLoopback = false,
                SupportsExclusive = true
            };
        }
    }

    public class VolumeController
    {
        private float _currentVolume = 1.0f;
        private bool _muted = false;

        public float Volume
        {
            get => _currentVolume;
            set => _currentVolume = Math.Clamp(value, 0.0f, 1.0f);
        }

        public bool Muted
        {
            get => _muted;
            set => _muted = value;
        }

        public float GetEffectiveVolume() => _muted ? 0.0f : _currentVolume;

        public void IncrementVolume(float step = 0.05f)
        {
            Volume = Math.Min(1.0f, _currentVolume + step);
        }

        public void DecrementVolume(float step = 0.05f)
        {
            Volume = Math.Max(0.0f, _currentVolume - step);
        }

        public void ToggleMute() => Muted = !Muted;
    }

    public class AudioLevelMeter
    {
        private readonly int _history_size;
        private readonly Queue<float> _peak_history;
        private float _rms = 0;
        private float _peak = 0;
        private float _peak_hold = 0;
        private int _peak_hold_frames = 0;
        private const int kPeakHoldFrames = 60;

        public AudioLevelMeter(int historySize = 100)
        {
            _history_size = historySize;
            _peak_history = new Queue<float>(historySize);
        }

        public void Process(float[] samples)
        {
            if (samples.Length == 0) return;

            float sum_sq = 0;
            float peak = 0;

            foreach (var s in samples)
            {
                float abs_s = MathF.Abs(s);
                sum_sq += s * s;
                if (abs_s > peak) peak = abs_s;
            }

            _rms = MathF.Sqrt(sum_sq / samples.Length);

            if (peak > _peak_hold)
            {
                _peak_hold = peak;
                _peak_hold_frames = kPeakHoldFrames;
            }
            else if (--_peak_hold_frames <= 0)
            {
                _peak_hold *= 0.99f;
            }

            _peak = peak;

            _peak_history.Enqueue(peak);
            if (_peak_history.Count > _history_size)
                _peak_history.Dequeue();
        }

        public float GetRmsDb() => _rms > 1e-7f ? 20f * MathF.Log10(_rms) : -100f;
        public float GetPeakDb() => _peak > 1e-7f ? 20f * MathF.Log10(_peak) : -100f;
        public float GetPeakHoldDb() => _peak_hold > 1e-7f ? 20f * MathF.Log10(_peak_hold) : -100f;
        public bool IsClipping() => _peak >= 0.999f;

        public float[] GetHistory()
        {
            return _peak_history.Select(p => p > 1e-7f ? 20f * MathF.Log10(p) : -100f).ToArray();
        }
    }

    public class DeviceManager
    {
        private readonly MicrophoneEnumerator _enumerator = new();
        private AudioDevice? _activeDevice;
        private readonly VolumeController _volumeCtrl = new();
        private readonly AudioLevelMeter _levelMeter = new();

        public event EventHandler<AudioDevice>? DeviceChanged;
        public event EventHandler<float[]>? LevelUpdated;

        public IReadOnlyList<AudioDevice> GetDevices() => _enumerator.GetInputDevices();

        public AudioDevice? ActiveDevice => _activeDevice;

        public bool SetDevice(string deviceId)
        {
            var device = _enumerator.GetInputDevices().FirstOrDefault(d => d.Id == deviceId);
            if (device == null) return false;
            _activeDevice = device;
            DeviceChanged?.Invoke(this, device);
            return true;
        }

        public void SetDefault()
        {
            _activeDevice = _enumerator.GetDefaultInputDevice();
        }

        public VolumeController GetVolumeController() => _volumeCtrl;
        public AudioLevelMeter GetLevelMeter() => _levelMeter;

        public DeviceCapabilities? GetActiveCapabilities()
        {
            return _activeDevice == null ? null : _enumerator.GetCapabilities(_activeDevice);
        }
    }
}
