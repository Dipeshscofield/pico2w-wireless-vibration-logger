#!/usr/bin/env python3
"""
Wireless Vibration Data Logger - Host Data Receiver
Receives vibration data from Raspberry Pi Pico 2W and logs to file
"""

import socket
import struct
import time
import argparse
import sys
import os
from datetime import datetime
from typing import Optional, Tuple
import threading


class VibrationDataLogger:
    def __init__(self, port: int = 5000, protocol: str = 'tcp', 
                 output_file: str = None, binary_output: bool = False):
        self.port = port
        self.protocol = protocol.lower()
        self.binary_output = binary_output
        self.output_file = output_file or f"vibration_data_{datetime.now().strftime('%Y%m%d_%H%M%S')}.csv"
        
        # Statistics
        self.bytes_received = 0
        self.samples_received = 0
        self.packets_received = 0
        self.start_time = None
        self.last_sequence = -1
        self.lost_packets = 0
        
        # Threading
        self.running = False
        self.stats_thread = None
        
    def start_server(self):
        """Start the data logger server"""
        if self.protocol == 'tcp':
            self._start_tcp_server()
        elif self.protocol == 'udp':
            self._start_udp_server()
        else:
            raise ValueError("Protocol must be 'tcp' or 'udp'")
    
    def _start_tcp_server(self):
        """Start TCP server to receive data"""
        print(f"Starting TCP server on port {self.port}")
        print(f"Output file: {self.output_file} ({'binary' if self.binary_output else 'text'})")
        
        server_socket = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
        server_socket.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
        server_socket.bind(('0.0.0.0', self.port))
        server_socket.listen(1)
        
        print("Waiting for Pico connection...")
        
        try:
            with open(self.output_file, 'wb' if self.binary_output else 'w') as output:
                if not self.binary_output:
                    output.write("timestamp_us,x,y,z\n")  # CSV header
                
                while True:
                    client_socket, address = server_socket.accept()
                    print(f"Connection from {address}")
                    
                    self.running = True
                    self.start_time = time.time()
                    self._start_stats_thread()
                    
                    try:
                        self._handle_tcp_client(client_socket, output)
                    except KeyboardInterrupt:
                        print("\nShutdown requested...")
                        break
                    except Exception as e:
                        print(f"Error handling client: {e}")
                    finally:
                        client_socket.close()
                        self.running = False
                        output.flush() #    Ensure all data is written
                        print("Client disconnected")
                        
        except KeyboardInterrupt:
            print("\nShutdown requested...")
        finally:
            server_socket.close()
            self.running = False
    
    def _start_udp_server(self):
        """Start UDP server to receive data"""
        print(f"Starting UDP server on port {self.port}")
        print(f"Output file: {self.output_file} ({'binary' if self.binary_output else 'text'})")
        
        server_socket = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        server_socket.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR,1)
        server_socket.bind(('0.0.0.0', self.port))
        
        print("Waiting for UDP data...")
        
        try:
            with open(self.output_file, 'wb' if self.binary_output else 'w') as output:
                if not self.binary_output:
                    output.write("sequence,timestamp_us,x,y,z\n")  # CSV header
                
                self.running = True
                self.start_time = time.time()
                self._start_stats_thread()
                
                while True:
                    try:
                        data, address = server_socket.recvfrom(1500)  # Max UDP payload
                        if not data:
                            continue
                            
                        self._process_udp_packet(data, output)
                        
                    except KeyboardInterrupt:
                        print("\nShutdown requested...")
                        break
                    except Exception as e:
                        print(f"Error receiving UDP data: {e}")
                        
        finally:
            server_socket.close()
            self.running = False
    
    def _handle_tcp_client(self, client_socket: socket.socket, output):
        """Handle TCP client connection"""
        buffer = b''
        sample_size = 12  # 3*2 bytes from xyz +2 bytes padding +4 bytes timestamp 
        
        while self.running:
            try:
                data = client_socket.recv(4096)
                if not data:
                    print("Client closed connection")
                    break
                
                buffer += data
                self.bytes_received += len(data)
                
                # Process complete samples
                while len(buffer) >= sample_size:
                    sample_data = buffer[:sample_size]
                    buffer = buffer[sample_size:]
                    
                    self._process_tcp_sample(sample_data, output)
                    
            except socket.timeout:
                continue
            except Exception as e:
                print(f"Error receiving data: {e}")
                break
    
    def _process_tcp_sample(self, sample_data: bytes, output):
        """Process a single TCP sample (raw ADXL345 data)"""
        if len(sample_data) < 12:
            return
            
       # Unpack: x(2), y(2), z(2),padding(2), timestamp(4) - matches adxl345_data_t structure         
        x, y, z, timestamp = struct.unpack('<3h2xI',sample_data)
        
        if self.binary_output:
            output.write(sample_data)
        else:
            output.write(f"{timestamp},{x},{y},{z}\n")
            
        self.samples_received += 1
        
        if self.samples_received % 1000 == 0:
            output.flush()  # Periodic flush
    
    def _process_udp_packet(self, packet_data: bytes, output):
        """Process UDP packet with sequence number"""
        if len(packet_data) < 4:
            return
            
        # Extract sequence number
        sequence = struct.unpack('<I', packet_data[:4])[0]
        
        # Check for lost packets
        if self.last_sequence >= 0:
            expected = self.last_sequence + 1
            if sequence != expected:
                lost = sequence - expected if sequence > expected else 0
                self.lost_packets += lost
                if lost > 0:
                    print(f"Lost {lost} packets (expected {expected}, got {sequence})")
        
        self.last_sequence = sequence
        self.packets_received += 1
        
        # Process samples in this packet
        sample_data = packet_data[4:]  # Skip sequence number
        sample_size = 12  # Same as TCP
        
        sample_count = len(sample_data) // sample_size
        for i in range(sample_count):
            start = i * sample_size
            end = start + sample_size
            if end <= len(sample_data):
                sample = sample_data[start:end]
                
                x, y, z, timestamp = struct.unpack('<3h2xI', sample)
                
                if self.binary_output:
                    output.write(sample)
                else:
                    output.write(f"{sequence},{timestamp},{x},{y},{z}\n")
                    
                self.samples_received += 1
        
        if self.packets_received % 100 == 0:
            output.flush()  # Periodic flush
    
    def _start_stats_thread(self):
        """Start background thread for statistics"""
        if self.stats_thread and self.stats_thread.is_alive():
            return
            
        self.stats_thread = threading.Thread(target=self._print_stats_periodically)
        self.stats_thread.daemon = True
        self.stats_thread.start()
    
    def _print_stats_periodically(self):
        """Print statistics every 5 seconds"""
        while self.running:
            time.sleep(5)
            if self.running:
                self._print_stats()
    
    def _print_stats(self):
        """Print current statistics"""
        if not self.start_time:
            return
            
        elapsed = time.time() - self.start_time
        if elapsed == 0:
            return
            
        bytes_per_sec = self.bytes_received / elapsed
        samples_per_sec = self.samples_received / elapsed
        
        print(f"\nStats: {elapsed:.1f}s elapsed")
        print(f"  Samples: {self.samples_received:,} ({samples_per_sec:.1f} samples/sec)")
        print(f"  Data: {self.bytes_received:,} bytes ({bytes_per_sec:.1f} bytes/sec)")
        
        if self.protocol == 'udp':
            print(f"  Packets: {self.packets_received:,}")
            if self.lost_packets > 0:
                loss_rate = (self.lost_packets / (self.packets_received + self.lost_packets)) * 100
                print(f"  Lost packets: {self.lost_packets} ({loss_rate:.2f}%)")


def main():
    parser = argparse.ArgumentParser(description='Vibration Data Logger Host')
    parser.add_argument('-p', '--port', type=int, default=5000,
                      help='Port to listen on (default: 5000)')
    parser.add_argument('-P', '--protocol', choices=['tcp', 'udp'], default='tcp',
                      help='Protocol to use (default: tcp)')
    parser.add_argument('-o', '--output', type=str,
                      help='Output file name (default: auto-generated)')
    parser.add_argument('-t', '--text', action='store_true',
                      help='Output as CSV text instead of binary')
    parser.add_argument('-b', '--binary', action='store_true',
                      help='Output as binary text instead of CSV')
    
    args = parser.parse_args()
    
    logger = VibrationDataLogger(
        port=args.port,
        protocol=args.protocol,
        output_file=args.output,
        binary_output=args.binary
    )
    
    try:
        logger.start_server()
    except KeyboardInterrupt:
        print("\nShutdown complete")
    except Exception as e:
        print(f"Error: {e}")
        return 1
    
    # Final statistics
    if logger.start_time:
        print("\n=== Final Statistics ===")
        logger._print_stats()
        
        if logger.protocol == 'udp' and logger.lost_packets > 0:
            total_packets = logger.packets_received + logger.lost_packets
            loss_rate = (logger.lost_packets / total_packets) * 100
            print(f"Total packet loss: {loss_rate:.2f}%")
    
    return 0


if __name__ == '__main__':
    sys.exit(main())