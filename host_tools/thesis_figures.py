#!/usr/bin/env python3
# analysis.py - generate thesis figures and numeric summaries

import os
import numpy as np
import pandas as pd
import matplotlib.pyplot as plt
from scipy.fft import rfft, rfftfreq

# === CONFIG ===
wrong_csv = "vibration_data_20250902_215654.csv"
correct_csv = "vibration_data_20250902_231658.csv"
out_dir = "figures"
os.makedirs(out_dir, exist_ok=True)

def load_try(path):
    try:
        df = pd.read_csv(path)
    except Exception:
        # try reading without header
        df = pd.read_csv(path, header=None)
        # assign generic names if at least 4 columns
        if df.shape[1] >= 4:
            df.columns = ["x","y","z","timestamp"]
    return df

df_wrong = load_try(wrong_csv)
df_correct = load_try(correct_csv)

# try to detect columns by name (common names)
def detect_cols(df):
    cols = df.columns.tolist()
    lowered = [c.lower() for c in cols]
    mapd = {}
    if 'timestamp_us' in lowered:
        mapd['ts'] = cols[lowered.index('timestamp_us')]
    elif 'timestamp' in lowered:
        mapd['ts'] = cols[lowered.index('timestamp')]
    else:
        mapd['ts'] = cols[-1]
    # x,y,z
    for axis in ('x','y','z'):
        if axis in lowered:
            mapd[axis] = cols[lowered.index(axis)]
    # fallback to positional
    if set(mapd.keys()) != set(['ts','x','y','z']) and len(cols) >= 4:
        mapd = {'ts': cols[0], 'x': cols[1], 'y': cols[2], 'z': cols[3]}
    return mapd

m_wrong = detect_cols(df_wrong)
m_correct = detect_cols(df_correct)

# extract arrays
def extract(df, mapping):
    ts = df[mapping['ts']].to_numpy().astype(np.int64)
    x = df[mapping['x']].to_numpy().astype(np.int64)
    y = df[mapping['y']].to_numpy().astype(np.int64)
    z = df[mapping['z']].to_numpy().astype(np.int64)
    return ts, x, y, z

ts_w, x_w, y_w, z_w = extract(df_wrong, m_wrong)
ts_c, x_c, y_c, z_c = extract(df_correct, m_correct)

# Basic stats function
def stats(ts, x, y, z):
    n = len(ts)
    duration_s = (ts[-1] - ts[0]) / 1e6 if n > 1 else 0
    intervals = np.diff(ts) if n > 1 else np.array([])
    mean_interval = intervals.mean() if intervals.size else np.nan
    sr = 1e6/mean_interval if not np.isnan(mean_interval) and mean_interval>0 else np.nan
    return {
        "n": n,
        "duration_s": duration_s,
        "mean_interval_us": mean_interval,
        "sample_rate_hz_est": sr,
        "x_mean": x.mean(),
        "x_std": x.std(),
        "y_mean": y.mean(),
        "y_std": y.std(),
        "z_mean": z.mean(),
        "z_std": z.std(),
        "x_min": x.min(),
        "x_max": x.max(),
        "y_min": y.min(),
        "y_max": y.max(),
        "z_min": z.min(),
        "z_max": z.max()
    }

s_wrong = stats(ts_w, x_w, y_w, z_w)
s_correct = stats(ts_c, x_c, y_c, z_c)
summary = pd.DataFrame([s_wrong, s_correct], index=["incorrect","corrected"])
summary.to_csv("csv_summary_stats.csv")

# Plotting time series overlay (first N samples or full)
N = min(2000, len(ts_c), len(ts_w))
t_w = (ts_w[:N] - ts_w[0]) / 1e6
t_c = (ts_c[:N] - ts_c[0]) / 1e6

for axis,label_w,label_c,ydata_w,ydata_c in [
    ('X', 'X_wrong', 'X_correct', x_w, x_c),
    ('Y', 'Y_wrong', 'Y_correct', y_w, y_c),
    ('Z', 'Z_wrong', 'Z_correct', z_w, z_c)
]:
    plt.figure(figsize=(10,3))
    plt.plot(t_w, ydata_w[:N], label="Incorrect")
    plt.plot(t_c, ydata_c[:N], label="Corrected")
    plt.xlabel("Time (s)")
    plt.ylabel(axis + " (LSB)")
    plt.title(f"Comparison {axis}-axis: incorrect vs corrected")
    plt.legend()
    plt.grid(True)
    plt.tight_layout()
    plt.savefig(os.path.join(out_dir, f"compare_{axis.lower()}_axis.png"))
    plt.close()

# Histograms (correct)
for axis,data in [('x', x_c), ('y', y_c), ('z', z_c)]:
    plt.figure(figsize=(6,4))
    plt.hist(data, bins=100)
    plt.title(f"Histogram {axis.upper()} (corrected)")
    plt.xlabel(f"{axis.upper()} (LSB)")
    plt.ylabel("Count")
    plt.tight_layout()
    plt.savefig(os.path.join(out_dir, f"hist_{axis}.png"))
    plt.close()

# intervals histogram (corrected)
if len(ts_c) > 1:
    intervals = np.diff(ts_c)
    plt.figure(figsize=(6,4))
    plt.hist(intervals, bins=200)
    plt.title("Inter-sample intervals (μs) — corrected")
    plt.xlabel("Interval (μs)")
    plt.ylabel("Count")
    plt.tight_layout()
    plt.savefig(os.path.join(out_dir, "intervals_hist.png"))
    plt.close()

# FFT (correct z)
if len(z_c) >= 256:
    import numpy as np
    Nfft = 2**14 if len(z_c) >= 2**14 else (len(z_c)//2)*2
    y = z_c[:Nfft] - np.mean(z_c[:Nfft])
    median_interval = np.median(np.diff(ts_c))
    fs = 1e6/median_interval
    yf = np.abs(rfft(y))
    xf = rfftfreq(Nfft, 1.0/fs)
    plt.figure(figsize=(8,4))
    plt.semilogy(xf, yf)
    plt.xlim(0, fs/2)
    plt.title("FFT of Z (corrected dataset)")
    plt.xlabel("Frequency (Hz)")
    plt.ylabel("Amplitude (arb.)")
    plt.tight_layout()
    plt.savefig(os.path.join(out_dir, "fft_z_correct.png"))
    plt.close()

print("Analysis complete. Figures in", out_dir, "and summary csv_summary_stats.csv")
