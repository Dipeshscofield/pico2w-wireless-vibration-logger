#!/usr/bin/env python3
"""
Vibration Data Analysis Tool
Analyzes collected vibration data and generates reports
"""

import struct
import argparse
import sys
import numpy as np
import matplotlib.pyplot as plt
from typing import List, Tuple, Dict
import json
from datetime import datetime
import os


class VibrationDataAnalyzer:
    def __init__(self, data_file: str):
        self.data_file = data_file
        self.timestamps = []
        self.x_data = []
        self.y_data = []
        self.z_data = []
        self.sample_rate = None
        
    def load_binary_data(self) -> bool:
        """Load binary vibration data"""
        try:
            with open(self.data_file, 'rb') as f:
                data = f.read()
            
            sample_size = 16  # 4 + 2*3 + 6 bytes padding
            sample_count = len(data) // sample_size
            
            print(f"Loading {sample_count:,} samples from {self.data_file}")
            
            for i in range(sample_count):
                offset = i * sample_size
                sample_data = data[offset:offset + sample_size]
                
                if len(sample_data) < 16:
                    break
                
                timestamp, x, y, z = struct.unpack('<I3h6x', sample_data)
                
                self.timestamps.append(timestamp)
                self.x_data.append(x)
                self.y_data.append(y)
                self.z_data.append(z)
            
            # Calculate sample rate
            if len(self.timestamps) > 1:
                time_diff = (self.timestamps[-1] - self.timestamps[0]) / 1e6
                self.sample_rate = len(self.timestamps) / time_diff
                print(f"Calculated sample rate: {self.sample_rate:.1f} Hz")
            
            return True
            
        except Exception as e:
            print(f"Error loading data: {e}")
            return False
    
    def load_csv_data(self) -> bool:
        """Load CSV vibration data with pandas fallback to pure csv parser"""
        # First try pandas
        try:
            import pandas as pd
            df = pd.read_csv(self.data_file)

            cols_lower = [c.lower() for c in df.columns]

            def find_col(candidates):
                for cand in candidates:
                    if cand in cols_lower:
                        return df.columns[cols_lower.index(cand)]
                return None

            ts_col = find_col(['timestamp_us', 'timestamp', 'time', 'ts'])
            x_col = find_col(['x', 'ax', 'accel_x'])
            y_col = find_col(['y', 'ay', 'accel_y'])
            z_col = find_col(['z', 'az', 'accel_z'])

            if ts_col is None:
                ts_col = df.columns[0]
            if x_col is None:
                try:
                    ts_idx = df.columns.get_loc(ts_col)
                    x_col = df.columns[ts_idx + 1]
                    y_col = df.columns[ts_idx + 2]
                    z_col = df.columns[ts_idx + 3]
                except Exception:
                    pass

            self.timestamps = df[ts_col].astype(int).tolist()
            self.x_data = df[x_col].astype(float).tolist()
            self.y_data = df[y_col].astype(float).tolist()
            self.z_data = df[z_col].astype(float).tolist()

            if len(self.timestamps) > 1:
                time_diff = (self.timestamps[-1] - self.timestamps[0]) / 1e6
                if time_diff > 0:
                    self.sample_rate = len(self.timestamps) / time_diff
            print(f"Loaded {len(self.timestamps):,} samples (pandas). Sample rate: {self.sample_rate:.1f} Hz")
            return True

        except Exception as e:
            print("Pandas loader failed, falling back to csv parser. Reason:", e)

        # --- Pure Python CSV fallback ---
        import csv
        try:
            timestamps, xs, ys, zs = [], [], [], []
            with open(self.data_file, 'r', newline='', encoding='utf-8') as fh:
                first_line = fh.readline()
                fh.seek(0)
                has_header = any(ch.isalpha() for ch in first_line)

                if has_header:
                    reader = csv.DictReader(fh)
                    for row in reader:
                        try:
                            t = int(row.get('timestamp_us') or row.get('timestamp') or list(row.values())[1])
                            xi = float(row.get('x') or list(row.values())[2])
                            yi = float(row.get('y') or list(row.values())[3])
                            zi = float(row.get('z') or list(row.values())[4])
                        except Exception:
                            continue
                        timestamps.append(t)
                        xs.append(xi)
                        ys.append(yi)
                        zs.append(zi)
                else:
                    reader = csv.reader(fh)
                    for parts in reader:
                        if not parts:
                            continue
                        try:
                            if len(parts) >= 5:
                                t = int(parts[1])
                                xi, yi, zi = float(parts[2]), float(parts[3]), float(parts[4])
                            elif len(parts) >= 4:
                                t = int(parts[0])
                                xi, yi, zi = float(parts[1]), float(parts[2]), float(parts[3])
                            else:
                                continue
                        except Exception:
                            continue
                        timestamps.append(t)
                        xs.append(xi)
                        ys.append(yi)
                        zs.append(zi)

            self.timestamps, self.x_data, self.y_data, self.z_data = timestamps, xs, ys, zs
            if len(self.timestamps) > 1:
                time_diff = (self.timestamps[-1] - self.timestamps[0]) / 1e6
                if time_diff > 0:
                    self.sample_rate = len(self.timestamps) / time_diff
            print(f"Loaded {len(self.timestamps):,} samples (csv fallback). Sample rate: {self.sample_rate:.1f} Hz")
            return True

        except Exception as e2:
            print("CSV fallback parser failed:", e2)
            return False
    
    def analyze_basic_stats(self) -> Dict:
        if not self.x_data:
            return {}
        
        x_arr = np.array(self.x_data)
        y_arr = np.array(self.y_data)
        z_arr = np.array(self.z_data)
        
        magnitude = np.sqrt(x_arr**2 + y_arr**2 + z_arr**2)
        
        stats = {
            'sample_count': len(self.x_data),
            'duration_s': (self.timestamps[-1] - self.timestamps[0]) / 1e6 if len(self.timestamps) > 1 else 0,
            'sample_rate_hz': self.sample_rate,
            'x_axis': {
                'min': float(np.min(x_arr)),
                'max': float(np.max(x_arr)),
                'mean': float(np.mean(x_arr)),
                'std': float(np.std(x_arr)),
                'rms': float(np.sqrt(np.mean(x_arr**2)))
            },
            'y_axis': {
                'min': float(np.min(y_arr)),
                'max': float(np.max(y_arr)),
                'mean': float(np.mean(y_arr)),
                'std': float(np.std(y_arr)),
                'rms': float(np.sqrt(np.mean(y_arr**2)))
            },
            'z_axis': {
                'min': float(np.min(z_arr)),
                'max': float(np.max(z_arr)),
                'mean': float(np.mean(z_arr)),
                'std': float(np.std(z_arr)),
                'rms': float(np.sqrt(np.mean(z_arr**2)))
            },
            'magnitude': {
                'min': float(np.min(magnitude)),
                'max': float(np.max(magnitude)),
                'mean': float(np.mean(magnitude)),
                'std': float(np.std(magnitude)),
                'rms': float(np.sqrt(np.mean(magnitude**2)))
            }
        }
        return stats
    
    def calculate_fft(self, axis: str = 'magnitude', max_freq: float = None) -> Tuple[np.ndarray, np.ndarray]:
        if axis == 'x':
            data = np.array(self.x_data)
        elif axis == 'y':
            data = np.array(self.y_data)
        elif axis == 'z':
            data = np.array(self.z_data)
        elif axis == 'magnitude':
            x_arr = np.array(self.x_data)
            y_arr = np.array(self.y_data)
            z_arr = np.array(self.z_data)
            data = np.sqrt(x_arr**2 + y_arr**2 + z_arr**2)
        else:
            raise ValueError("axis must be 'x', 'y', 'z', or 'magnitude'")
        
        fft = np.fft.fft(data)
        freqs = np.fft.fftfreq(len(data), 1.0 / self.sample_rate)
        
        n = len(freqs) // 2
        freqs = freqs[:n]
        fft_magnitude = np.abs(fft[:n]) * 2 / len(data)
        
        if max_freq:
            mask = freqs <= max_freq
            freqs = freqs[mask]
            fft_magnitude = fft_magnitude[mask]
        
        return freqs, fft_magnitude
    
    def plot_time_series(self, duration_s: float = None, save_path: str = None):
        if not self.x_data:
            print("No data to plot")
            return
        
        time_s = np.array([(t - self.timestamps[0]) / 1e6 for t in self.timestamps])
        
        if duration_s:
            mask = time_s <= duration_s
            time_s = time_s[mask]
            x_plot = np.array(self.x_data)[mask]
            y_plot = np.array(self.y_data)[mask]
            z_plot = np.array(self.z_data)[mask]
        else:
            x_plot = np.array(self.x_data)
            y_plot = np.array(self.y_data)
            z_plot = np.array(self.z_data)
        
        fig, axes = plt.subplots(3, 1, figsize=(12, 8), sharex=True)
        
        axes[0].plot(time_s, x_plot, 'r-', linewidth=0.5)
        axes[0].set_ylabel('X Acceleration')
        axes[0].grid(True, alpha=0.3)
        
        axes[1].plot(time_s, y_plot, 'g-', linewidth=0.5)
        axes[1].set_ylabel('Y Acceleration')
        axes[1].grid(True, alpha=0.3)
        
        axes[2].plot(time_s, z_plot, 'b-', linewidth=0.5)
        axes[2].set_ylabel('Z Acceleration')
        axes[2].set_xlabel('Time (s)')
        axes[2].grid(True, alpha=0.3)
        
        plt.suptitle(f'Vibration Time Series - {os.path.basename(self.data_file)}')
        plt.tight_layout()
        
        if save_path:
            plt.savefig(save_path, dpi=150, bbox_inches='tight')
            print(f"Time series plot saved to: {save_path}")
        else:
            plt.show()
    
    def plot_frequency_spectrum(self, axis: str = 'magnitude', max_freq: float = 1600, save_path: str = None):
        if not self.x_data:
            print("No data to plot")
            return
        
        freqs, fft_mag = self.calculate_fft(axis, max_freq)
        
        plt.figure(figsize=(12, 6))
        plt.semilogy(freqs, fft_mag)
        plt.xlabel('Frequency (Hz)')
        plt.ylabel('Magnitude')
        plt.title(f'Frequency Spectrum - {axis.upper()} axis - {os.path.basename(self.data_file)}')
        plt.grid(True, alpha=0.3)
        
        if save_path:
            plt.savefig(save_path, dpi=150, bbox_inches='tight')
            print(f"Frequency spectrum saved to: {save_path}")
        else:
            plt.show()
    
    def generate_report(self, output_file: str = None):
        if not output_file:
            timestamp = datetime.now().strftime('%Y%m%d_%H%M%S')
            output_file = f"vibration_analysis_{timestamp}.json"
        
        stats = self.analyze_basic_stats()
        
        report = {
            'file_info': {
                'filename': os.path.basename(self.data_file),
                'file_size_bytes': os.path.getsize(self.data_file),
                'analysis_timestamp': datetime.now().isoformat()
            },
            'statistics': stats
        }
        
        if self.sample_rate and len(self.x_data) > 0:
            try:
                freqs, fft_mag = self.calculate_fft('magnitude', 1600)
                from scipy.signal import find_peaks
                peaks, _ = find_peaks(fft_mag, height=np.max(fft_mag) * 0.1)
                dominant_freqs = []
                for peak in peaks[:10]:
                    dominant_freqs.append({
                        'frequency_hz': float(freqs[peak]),
                        'magnitude': float(fft_mag[peak])
                    })
                report['frequency_analysis'] = {
                    'dominant_frequencies': dominant_freqs,
                    'max_frequency_analyzed_hz': float(np.max(freqs))
                }
            except ImportError:
                print("scipy is required for peak detection. Install with: pip install scipy")
            except Exception as e:
                print(f"Error in frequency analysis: {e}")
        
        with open(output_file, 'w') as f:
            json.dump(report, f, indent=2)
        
        print(f"Analysis report saved to: {output_file}")
        return report
    
    def print_summary(self):
        stats = self.analyze_basic_stats()
        if not stats:
            print("No data available")
            return
        
        print("\n" + "="*60)
        print("VIBRATION DATA ANALYSIS SUMMARY")
        print("="*60)
        
        print(f"File: {os.path.basename(self.data_file)}")
        print(f"Samples: {stats['sample_count']:,}")
        print(f"Duration: {stats['duration_s']:.2f} seconds")
        print(f"Sample Rate: {stats['sample_rate_hz']:.1f} Hz")
        
        print(f"\n{'Axis':<6} {'Min':<8} {'Max':<8} {'Mean':<8} {'RMS':<8} {'Std Dev':<8}")
        print("-" * 50)
        
        for axis in ['x', 'y', 'z']:
            data = stats[f'{axis}_axis']
            print(f"{axis.upper():<6} {data['min']:<8.0f} {data['max']:<8.0f} {data['mean']:<8.1f} {data['rms']:<8.1f} {data['std']:<8.1f}")
        
        mag_data = stats['magnitude']
        print(f"{'Mag':<6} {mag_data['min']:<8.1f} {mag_data['max']:<8.1f} {mag_data['mean']:<8.1f} {mag_data['rms']:<8.1f} {mag_data['std']:<8.1f}")


def main():
    parser = argparse.ArgumentParser(description='Vibration Data Analysis Tool')
    parser.add_argument('data_file', help='Input data file (binary or CSV)')
    parser.add_argument('-f', '--format', choices=['binary', 'csv', 'auto'], default='auto',
                      help='Data format (default: auto-detect)')
    parser.add_argument('-r', '--report', type=str,
                      help='Generate JSON report (specify output filename)')
    parser.add_argument('--plot-time', action='store_true',
                      help='Plot time series')
    parser.add_argument('--plot-freq', action='store_true',
                      help='Plot frequency spectrum')
    parser.add_argument('--duration', type=float,
                      help='Limit time series plot duration (seconds)')
    parser.add_argument('--max-freq', type=float, default=1600,
                      help='Maximum frequency for spectrum (Hz, default: 1600)')
    parser.add_argument('--save-plots', type=str,
                      help='Directory to save plots')
    
    args = parser.parse_args()
    
    if not os.path.exists(args.data_file):
        print(f"Error: File not found: {args.data_file}")
        return 1
    
    analyzer = VibrationDataAnalyzer(args.data_file)
    
    if args.format == 'auto':
        if args.data_file.endswith('.csv'):
            success = analyzer.load_csv_data()
        else:
            success = analyzer.load_binary_data()
    elif args.format == 'binary':
        success = analyzer.load_binary_data()
    elif args.format == 'csv':
        success = analyzer.load_csv_data()
    
    if not success:
        return 1
    
    analyzer.print_summary()
    
    if args.report:
        analyzer.generate_report(args.report)
    
    plot_dir = None
    if args.save_plots:
        plot_dir = args.save_plots
        os.makedirs(plot_dir, exist_ok=True)
    
    if args.plot_time:
        save_path = None
        if plot_dir:
            base_name = os.path.splitext(os.path.basename(args.data_file))[0]
            save_path = os.path.join(plot_dir, f"{base_name}_timeseries.png")
        analyzer.plot_time_series(args.duration, save_path)
    
    if args.plot_freq:
        save_path = None
        if plot_dir:
            base_name = os.path.splitext(os.path.basename(args.data_file))[0]
            save_path = os.path.join(plot_dir, f"{base_name}_spectrum.png")
        analyzer.plot_frequency_spectrum('magnitude', args.max_freq, save_path)
    
    return 0


if __name__ == '__main__':
    sys.exit(main())
