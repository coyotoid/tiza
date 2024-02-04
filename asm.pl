#!/usr/bin/env perl
# Copyright © 2023, 2024 Lobo Torres <lobo@mutt.computer>
# SPDX-License-Identifier: BSD-2-Clause

use 5.26.0;
use feature qw(signatures fc);
use strict;
use warnings;
use utf8;
use integer;

use Encode qw(decode encode);

my @opcodes = qw(
	lit dup swap zap push pop jump jmpf call calf ret load stor rlod
	rsto eq neq gt lt add sub mul div and or xor not shft int
);

my %macros;

sub preprocess ($infile) {
	open( my $infh, '<:unix', $infile ) or die "can't open $infile: $!\n";
	read( $infh, my $infc, -s $infh );
	close($infh);

	my @lines;
	my @chars;
	my $lvl = 0;
	foreach my $char ( split( //, $infc ) ) {
		if    ( $char eq "(" ) { $lvl++; }
		if    ( $lvl == 0 )    { push @chars, $char; }
		elsif ( $char eq ")" ) { $lvl--; }
	}

	my @lin1     = split( /\n+/, join( "", @chars ) );
	my $in_macro = 0;
	my $macro_name;
	my $linum = 1;

	foreach my $line (@lin1) {
		$line =~ s/^\s+|\s+$//g;
		my $sigil = substr( $line, 0, 1 );

		if ( $sigil eq "=" ) {
			my @parts     = split( " ", substr( $line, 1 ) );
			my $directive = $parts[0];

			if ( $directive eq "include" ) {
				my @prlines = preprocess(
					join( " ", @parts[ 1 .. ( scalar(@parts) - 1 ) ] ) );
				foreach my $pline (@prlines) {
					push @lines, $pline;
				}
			}
			elsif ( $directive eq "def" ) {
				if ( @parts == 2 ) {
					$in_macro            = 1;
					$macro_name          = $parts[1];
					@macros{$macro_name} = ();
				}
				else {
					@macros{ $parts[1] } = ();
					push @{ $macros{ $parts[1] } },
					  join( " ", @parts[ 2 .. ( scalar(@parts) - 1 ) ] );
				}
			}
			elsif ( $directive eq "end" && $in_macro ) {
				$in_macro   = 0;
				$macro_name = undef;
			}
			else {
				die
				  "invalid preprocessing directive \"$line\" at line $linum\n";
			}
		}
		elsif ( $sigil ne ";" ) {
			if ($in_macro) {
				push @{ $macros{$macro_name} }, $line;
			}
			else {
				if ( $sigil eq "%" ) {
					my $name     = substr( $line, 1 );
					my $macrodef = $macros{$name};
					if ( defined $macrodef ) {
						foreach my $mline ( @{$macrodef} ) {
							push @lines, $mline;
						}
					}
					else {
						die "undefined macro \"$name\" at line $linum\n;";
					}
				}
				else {
					push @lines, $line if length($line);
				}
			}
		}

		$linum++;
	}

	return @lines;
}

sub match_opcode ($op) {
	my ($index) = grep { fc( $opcodes[$_] ) eq fc($op) } ( 0 .. @opcodes - 1 );
	return $index + 1 if defined $index;
	($index) = grep { substr( fc( $opcodes[$_] ), 0, 2 ) eq fc($op) }
	  ( 0 .. @opcodes - 1 );
	return $index + 1 if defined $index;
	return -1;
}

my ( $infile, $outfile ) = @ARGV;
die "usage: $0 infile outfile\n" unless defined $infile and defined $outfile;

my @lines = preprocess($infile);

my %labels;
my %labelrefs;

my $pc    = 0;
my $maxpc = 0;
my @rom   = (0) x 65536;

foreach my $line (@lines) {
	my $sigil = substr( $line, 0, 1 );
	my $rest  = substr( $line, 1 );
	$rest =~ s/^\s+|\s+$//g;

	if ( $sigil eq "|" ) {
		$pc = hex($rest);
	}
	elsif ( $sigil eq "@" ) {
		$labels{$rest} = $pc;
	}
	elsif ( $sigil eq '"' ) {
		my $encoded = encode( "UTF-32LE", decode( "UTF8", $rest ) );
		$pc += length($encoded) / 4 + 1;
	}
	else {
		$pc++;
	}
}

say STDERR "=> labels:";
foreach my $name ( sort { $labels{$a} <=> $labels{$b} } keys %labels ) {
	printf STDERR "   |%04x @%s\n", $labels{$name}, $name;
}

$pc = 0;

foreach my $line (@lines) {
	my $sigil = substr( $line, 0, 1 );
	my $rest  = substr( $line, 1 );
	$rest =~ s/^\s+|\s+$//g;

	if ( $sigil eq "*" ) {
		$rom[$pc] = $pc;
		$pc++;
	}
	elsif ( $sigil eq "|" ) {
		$pc = hex($rest);
	}
	elsif ( $sigil eq "~" ) {
		die "unknown label :$rest\n" unless defined $labels{$rest};
		$rom[ $pc++ ] = $labels{$rest};
	}
	elsif ( $sigil eq "#" ) {
		$rom[ $pc++ ] = hex($rest);
	}
	elsif ( $sigil eq '$' ) {
		$rom[ $pc++ ] = 0 + $rest;
	}
	elsif ( $sigil eq '"' ) {
		my $encoded = encode( "UTF-32LE", decode( "UTF8", $rest ) );
		my $len     = length($encoded) / 4;
		$rom[ $pc++ ] = $len;
		foreach my $ix ( 0 .. $len - 1 ) {
			$rom[ $pc++ ] =
			  unpack( "L<", substr( $encoded, $ix * 4, $ix * 4 + 4 ) );
		}
	}
	elsif ( $sigil eq "'" ) {
		my $encoded = encode( "UTF-32LE", decode( "UTF8", $rest ) );
		$rom[ $pc++ ] =
		  unpack( "L<", substr( $encoded, 0, 4 ) );
	}
	elsif ( $sigil eq '@' ) {}
	else {
		my @lineops = split( " ", $line );
		my @ops     = ();
		foreach my $op (@lineops) {
			my $ix = match_opcode($op);
			die "unknown opcode $op" if $ix < 0;
			push @ops, $ix;
		}
		for ( my $i = scalar(@ops) ; $i < 4 ; $i++ ) {
			push @ops, 0;
		}
		$rom[ $pc++ ] = unpack( "L<", pack( "C4", @ops ) );
	}

	$maxpc = ( $pc, $maxpc )[ $pc < $maxpc ];
}

open( my $output, ">", $outfile ) or die "Can't open $outfile";
binmode($output);
for ( my $i = 0 ; $i < $maxpc ; $i++ ) {
	print $output pack( "L<", $rom[$i] );
}
close($output);

my $bytes = $maxpc * 4;
say STDERR "=> assembled $outfile ($maxpc cells, $bytes bytes, "
  . scalar( keys %labels )
  . " labels)"
