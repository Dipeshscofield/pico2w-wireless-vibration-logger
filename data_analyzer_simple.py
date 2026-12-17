#!/usr/bin/env python3
"""Simple CSV Vibration Analyzer - No dependencies"""

import csv
import math
import sys

def analyze_vibration(csv_file):
    print(f"Analyzing {csv_file}...")
    
    # Read data
    timestamps = []
    x_data = []
    y_data = []
    z_data = []
    
    try:
        with open(csv_file, 'r') as f:
            reader = csv.reader(f)
            header = next(reader)  # Skip header
            print(f"Header: {header}")
            
            for row in reader:
                if len(row) >= 4:
                    # Handle different formats
                    if len(row) == 4:  # timestamp,x,y,z
                        timestamps.append(int(row[0]))
                        x_data.append(int(row[1]))
                        y_data.append(int(row[2]))
                        z_data.append(int(row[3]))
                    else:  # seq,timestamp,x,y,z
                        timestamps.append(int(row[1]))
                        x_data.append(int(row[2]))
                        y_data.append(int(row[3]))
                        z_data.append(int(row[4]))
    except Exception as e:
        print(f"Error reading CSV: {e}")
        return
    
    if not x_data:
        print("No data found in CSV file!")
        return
    
    print(f"\nLoaded {len(x_data)} samples")
    
    # Calculate basic stats
    def calc_stats(data, name):
        min_val = min(data)
        max_val = max(data)
        avg_val = sum(data) / len(data)
        
        # RMS
        rms = math.sqrt(sum(x*x for x in data) / len(data))
        
        print(f"\n{name}-Axis:")
        print(f"  Min: {min_val}")
        print(f"  Max: {max_val}")
        print(f"  Average: {avg_val:.1f}")
        print(f"  RMS: {rms:.1f}")
        print(f"  Peak-to-Peak: {max_val - min_val}")
    
    calc_stats(x_data, "X")
    calc_stats(y_data, "Y")
    calc_stats(z_data, "Z")
    
    # Calculate overall vibration
    print("\nOverall Vibration:")
    magnitudes = []
    for i in range(len(x_data)):
        mag = math.sqrt(x_data[i]*x_data[i] + y_data[i]*y_data[i] + z_data[i]*z_data[i])
        magnitudes.append(mag)
    
    avg_mag = sum(magnitudes) / len(magnitudes)
    max_mag = max(magnitudes)
    
    print(f"  Average Magnitude: {avg_mag:.1f}")
    print(f"  Maximum Magnitude: {max_mag:.1f}")
    
    # Simple vibration detection
    print("\nVibration Level:")
    if avg_mag < 100:
        print("  MINIMAL - Device appears stationary")
    elif avg_mag < 1000:
        print("  MODERATE - Normal vibration detected")
    else:
        print("  HIGH - Significant vibration detected")
    
    # Sample rate calculation
    if len(timestamps) > 1:
        duration_us = timestamps[-1] - timestamps[0]
        duration_s = duration_us / 1000000.0
        sample_rate = len(timestamps) / duration_s
        print(f"\nSample Rate: {sample_rate:.1f} Hz")
        print(f"Duration: {duration_s:.1f} seconds")

if __name__ == "_main_":
    if len(sys.argv) < 2:
        print("Usage: python simple_analyzer.py <csv_file>")
        sys.exit(1)
    
    analyze_vibration(sys.argv[1])