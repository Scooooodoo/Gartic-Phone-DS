#!/usr/bin/env python3
"""Repack a prepared bundle for an updated guest, retaining its signed startup.

The input bundle is validated and preserved. Choose a different output path.
No station ROM is downloaded or modified.
"""
import argparse,hashlib,json
from pathlib import Path
import embed_download_play as embed
import prepare_download_play as dp

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--base-bundle',type=Path,required=True)
    parser.add_argument('--guest',type=Path,required=True)
    parser.add_argument('--output',type=Path,required=True)
    args=parser.parse_args()
    base,guest,output=(p.expanduser().resolve() for p in (args.base_bundle,args.guest,args.output))
    if output in (base,guest):parser.error('Choose an output separate from both inputs.')
    bootstrap=embed.split_bundle(base.read_bytes())[0]
    native=guest.read_bytes();payload,icon=dp.guest_payload(native)
    data=dp.make_bundle(bootstrap,dp.station_menu(icon),payload,icon)
    lengths=embed.validate_bundle(data,native)
    assert embed.split_bundle(data)[0]==bootstrap
    manifest=dict(format='GPDPB001',build=dp.BUILD,protocol=dp.PROTOCOL,station_sha1=None,
        guest_source_sha256=hashlib.sha256(native).hexdigest(),bundle_sha256=hashlib.sha256(data).hexdigest(),
        signed_startup_sha256=hashlib.sha256(bootstrap).hexdigest(),lengths=lengths)
    embed.write_if_changed(output,data)
    embed.write_if_changed(output.with_name(output.name+'.json'),(json.dumps(manifest,indent=2)+'\n').encode())
    print(json.dumps(manifest,indent=2))

if __name__=='__main__':main()
